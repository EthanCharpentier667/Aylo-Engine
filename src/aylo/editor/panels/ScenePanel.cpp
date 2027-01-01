/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ScenePanel
*/

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/geometric.hpp>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "FieldEditor.hpp"
#include "MaterialDrop.hpp"
#include "Notice.hpp"
#include "Panels.hpp"
#include "SceneActions.hpp"
#include "ScenePicture.hpp"
#include "ScenePreviews.hpp"
#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/contract/renderer/drawing/Lines3D.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/view/CameraView.hpp"
#include "aylo/contract/renderer/view/CameraView3D.hpp"
#include "aylo/contract/renderer/view/ScenePreview.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetFiles.hpp"
#include "editor/EditorState.hpp"
#include "editor/anim/AnimationDebug.hpp"
#include "editor/gui/GuiMesh.hpp"
#include "editor/gui/HeldMouse.hpp"
#include "editor/gui/Text.hpp"
#include "editor/scene/EditorLight.hpp"
#include "editor/scene/Extent.hpp"
#include "editor/scene/Gizmo.hpp"
#include "editor/scene/Isolation.hpp"
#include "editor/scene/LightGizmos.hpp"
#include "editor/scene/ObjectTemplates.hpp"
#include "editor/scene/Picking.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/ComponentValues.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::editor::panels {

namespace {
namespace transform = plugins::transform;
using scene::GizmoHandle;
using scene::GizmoPivot;
using scene::GizmoTool;
using scene::SceneMode;

constexpr float kHandlePixels = 80.0F;    ///< About how long a gizmo handle is on screen.
constexpr float kHandleTolerance = 7.0F;  ///< How near a handle the mouse grabs it, in pixels.
constexpr float kPickTolerance = 16.0F;   ///< 2D: how near an entity's origin a click picks it, in pixels.
constexpr int kGridHalf = 20;             ///< 3D: grid lines on each side of the pivot.
constexpr float kGridSetBack = 1.003F;    ///< How far the grid is drawn, for a distance of 1 to the camera.
constexpr std::array<ImU32, 3> kAxisColors{IM_COL32(235, 80, 80, 255), IM_COL32(110, 210, 90, 255),
                                           IM_COL32(80, 140, 240, 255)};
constexpr ImU32 kActiveColor = IM_COL32(250, 220, 70, 255);  ///< A handle grabbed or under the mouse.
// Nerd Font icons (Font Awesome crosshairs U+F05B and dot-circle U+F192, UTF-8 bytes) of the Pivot / Center button.
constexpr const char* kPivotIcon = "\xEF\x81\x9B";
constexpr const char* kCenterIcon = "\xEF\x86\x92";

/// @return @p length window units as framebuffer pixels, at least 1.
std::uint32_t toPixels(float length, float scale) {
    return static_cast<std::uint32_t>(std::max(1.0F, std::round(length * scale)));
}

/// @brief What is selected, and how it was found.
struct Selection {
    ecs::Entity entity;                 ///< The entity the gizmo moves.
    std::optional<std::uint32_t> node;  ///< While editing, its node.
    bool movable{true};                 ///< False: inside an instance, whose capsule it is moved in.
};

/// @return Whether @p node is the root of the actor shown alone, which stays at its anchor (scene::Isolation).
bool isHeldRoot(const EditorState& state, std::optional<std::uint32_t> node) { return state.prefab && node == 0U; }

/// @return The capsule edited, if any.
plugins::capsule::Capsule* editCapsule(EditorState& state) {
    const auto id = state.getEdited();
    auto capsules = state.world->getResources().getMut<plugins::capsule::Capsules>();
    if (!id || !capsules || capsules->find(*id) == nullptr) {
        return nullptr;
    }
    return &capsules->edit(*id);
}

/// @return What the gizmo moves: the entity selected while playing, the selected node's entity while editing.
std::optional<Selection> selectionOf(EditorState& state) {
    if (state.play.isPlaying()) {
        if (state.world->isAlive(state.selected)) {
            return Selection{.entity = state.selected};
        }
        return std::nullopt;
    }
    const plugins::capsule::Capsule* capsule = editCapsule(state);
    if (capsule == nullptr || !state.selectedNode) {
        return std::nullopt;
    }
    if (const std::optional<ecs::Entity> inner = state.getSelectedInnerEntity()) {
        return Selection{.entity = *inner, .movable = false};
    }
    const std::optional<ecs::Entity> entity = scene::entityOfNode(*state.world, *capsule, *state.selectedNode);
    if (!entity) {
        return std::nullopt;
    }
    return Selection{.entity = *entity, .node = state.selectedNode};
}

/// @return The other nodes selected than the one the gizmo shows, with their entities and transforms, to move along:
/// those with a Transform3D for a drag in 3D (@p spatial), a Transform2D in 2D.
std::vector<SceneFollower> followersOf(EditorState& state, const Selection& selection, bool spatial) {
    std::vector<SceneFollower> followers;
    const plugins::capsule::Capsule* capsule = editCapsule(state);
    if (capsule == nullptr || state.play.isPlaying()) {
        return followers;
    }
    // A node under another selected one moves with it already; under a selected node, the gizmo's moves all alone.
    const std::vector<std::uint32_t> topmost = scene::topmostNodes(*capsule, state.getSelectedNodes());
    if (std::ranges::find(topmost, selection.node) == topmost.end()) {
        return followers;
    }
    const ecs::Components& components = state.world->getComponents();
    for (const std::uint32_t node : topmost) {
        const std::optional<ecs::Entity> entity = scene::entityOfNode(*state.world, *capsule, node);
        if (node == selection.node || !entity || *entity == selection.entity) {
            continue;
        }
        SceneFollower follower{.entity = *entity, .node = node};
        const auto* local3D = components.get<transform::Transform3D>(*entity);
        const auto* local2D = components.get<transform::Transform2D>(*entity);
        if (spatial && local3D != nullptr) {
            follower.start3D = *local3D;
            followers.push_back(follower);
        } else if (!spatial && local2D != nullptr) {
            follower.start2D = *local2D;
            followers.push_back(follower);
        }
    }
    return followers;
}

/// @return The grid of the 3D world around the pivot, on the ground (y = 0), and the X and Z axes through @p origin.
/// Every point is a little farther from the camera than it should, along its own ray, so it is seen where it should be
/// and a floor at y = 0 covers it: at the same depth, the two flicker as the camera moves.
std::vector<contract::renderer::Lines3D> gridAround(const scene::SceneCamera& camera, glm::vec3 origin) {
    contract::renderer::Lines3D grid{.color = {0.45F, 0.45F, 0.5F, 1.0F}};
    contract::renderer::Lines3D axisX{.color = {0.85F, 0.3F, 0.3F, 1.0F}};
    contract::renderer::Lines3D axisZ{.color = {0.3F, 0.5F, 0.9F, 1.0F}};
    const glm::vec3 eye = camera.position();
    const auto add = [eye](contract::renderer::Lines3D& lines, glm::vec3 from, glm::vec3 to) {
        lines.points.push_back(eye + (kGridSetBack * (from - eye)));
        lines.points.push_back(eye + (kGridSetBack * (to - eye)));
    };
    const float baseX = std::round(camera.pivot.x);
    const float baseZ = std::round(camera.pivot.z);
    const auto extent = static_cast<float>(kGridHalf);
    for (int line = -kGridHalf; line <= kGridHalf; ++line) {
        const float x = baseX + static_cast<float>(line);
        const float z = baseZ + static_cast<float>(line);
        add(x == origin.x ? axisZ : grid, {x, 0.0F, baseZ - extent}, {x, 0.0F, baseZ + extent});
        add(z == origin.z ? axisX : grid, {baseX - extent, 0.0F, z}, {baseX + extent, 0.0F, z});
    }
    return {std::move(grid), std::move(axisX), std::move(axisZ)};
}

/// @brief Where the gizmo sits, in world units: on the node it shows, or at the center of the selection.
struct GizmoPlace {
    std::optional<glm::vec3> at3D;  ///< In 3D; none: the node has no GlobalTransform3D.
    std::optional<glm::vec2> at2D;  ///< In 2D; none: the node has no GlobalTransform2D.
};

/// @return Where the gizmo of @p selection sits: on its node (GizmoPivot::kPivot), or at the center of its node and of
/// the other selected ones that move along (GizmoPivot::kCenter).
GizmoPlace placeOf(EditorState& state, const Selection& selection, bool spatial) {
    std::vector<ecs::Entity> moved{selection.entity};
    if (state.gizmoPivot == GizmoPivot::kCenter) {
        for (const SceneFollower& follower : followersOf(state, selection, spatial)) {
            moved.push_back(follower.entity);
        }
    }
    const ecs::Components& components = state.world->getComponents();
    GizmoPlace place;
    if (components.get<transform::GlobalTransform3D>(selection.entity) != nullptr) {
        glm::vec3 sum{0.0F};
        float count = 0.0F;
        for (const ecs::Entity entity : moved) {
            if (const auto* pose = components.get<transform::GlobalTransform3D>(entity)) {
                sum += pose->position;
                count += 1.0F;
            }
        }
        place.at3D = sum / count;
    }
    if (components.get<transform::GlobalTransform2D>(selection.entity) != nullptr) {
        glm::vec2 sum{0.0F};
        float count = 0.0F;
        for (const ecs::Entity entity : moved) {
            if (const auto* pose = components.get<transform::GlobalTransform2D>(entity)) {
                sum += pose->position;
                count += 1.0F;
            }
        }
        place.at2D = sum / count;
    }
    return place;
}

/// @return The 3D gizmo's handles at @p at (world units), in window units; none when it is behind the camera.
std::optional<std::array<GizmoHandle, 3>> handles3D(const scene::SceneCamera& camera, const Picture& picture,
                                                    const contract::renderer::CameraView3D& view, glm::vec3 at) {
    const std::optional<glm::vec2> origin = view.worldToScreen(at);
    if (!origin) {
        return std::nullopt;
    }
    const float length = glm::length(camera.position() - at) * 0.15F;
    std::array<GizmoHandle, 3> handles{};
    for (std::uint8_t axis = 0; axis < 3; ++axis) {
        const glm::vec3 end =
            at + glm::vec3{axis == 0 ? length : 0.0F, axis == 1 ? length : 0.0F, axis == 2 ? length : 0.0F};
        const std::optional<glm::vec2> tip = view.worldToScreen(end);
        if (!tip) {
            return std::nullopt;
        }
        const ImVec2 from = picture.toWindow(*origin);
        const ImVec2 to = picture.toWindow(*tip);
        handles.at(axis) =
            GizmoHandle{.axis = axis, .from = {from.x, from.y}, .to = {to.x, to.y}, .worldLength = length};
    }
    return handles;
}

/// @return The 2D gizmo's handles (X and Y; the third is unused) at @p at (world units), in window units.
std::array<GizmoHandle, 3> handles2D(const scene::SceneCamera& camera, const Picture& picture,
                                     const contract::renderer::CameraView& view, glm::vec2 at) {
    const float length = kHandlePixels / std::max(camera.zoom, 0.01F);
    const ImVec2 from = picture.toWindow(view.worldToScreen(at));
    std::array<GizmoHandle, 3> handles{};
    for (std::uint8_t axis = 0; axis < 2; ++axis) {
        const glm::vec2 end = at + glm::vec2{axis == 0 ? length : 0.0F, axis == 1 ? length : 0.0F};
        const ImVec2 to = picture.toWindow(view.worldToScreen(end));
        handles.at(axis) =
            GizmoHandle{.axis = axis, .from = {from.x, from.y}, .to = {to.x, to.y}, .worldLength = length};
    }
    return handles;
}

/// @return The gizmo's handles at the selection, in window units, and how many there are (3 in 3D, 2 in 2D); none
/// when it cannot be shown.
std::optional<std::array<GizmoHandle, 3>> handlesOf(const scene::SceneCamera& camera, const Picture& picture,
                                                    const GizmoPlace& place, std::size_t& count) {
    if (picture.view3D) {
        count = 3;
        return place.at3D ? handles3D(camera, picture, *picture.view3D, *place.at3D) : std::nullopt;
    }
    count = 2;
    if (!picture.view2D || !place.at2D) {
        return std::nullopt;
    }
    return handles2D(camera, picture, *picture.view2D, *place.at2D);
}

/// @brief Draws the gizmo's handles, the one under the mouse or dragged in another colour.
void drawGizmo(ImDrawList& list, GizmoTool tool, std::span<const GizmoHandle> handles,
               std::optional<std::uint8_t> hot) {
    for (const GizmoHandle& handle : handles) {
        const ImU32 color = hot == handle.axis ? kActiveColor : kAxisColors.at(handle.axis);
        const ImVec2 from{handle.from.x, handle.from.y};
        const ImVec2 to{handle.to.x, handle.to.y};
        list.AddLine(from, to, color, 3.0F);
        switch (tool) {
            case GizmoTool::kMove:
                list.AddCircleFilled(to, 6.0F, color);
                break;
            case GizmoTool::kRotate:
                list.AddCircle(to, 8.0F, color, 0, 2.5F);
                break;
            case GizmoTool::kScale:
                list.AddRectFilled(ImVec2{to.x - 5.0F, to.y - 5.0F}, ImVec2{to.x + 5.0F, to.y + 5.0F}, color);
                break;
        }
    }
}

/// @brief Moves the camera with the mouse and the keys, as Unity's Scene view does.
/// @return Whether the right mouse button is down (fly mode), so the tool keys are left alone.
bool moveCamera(const EditorState& state, scene::SceneCamera& camera, const Picture& picture, bool hovered) {
    const ImGuiIO& io = ImGui::GetIO();
    const glm::vec2 delta{io.MouseDelta.x, io.MouseDelta.y};
    // Asked for each button, not only until one is held: each remembers its own press.
    const bool left = gui::isHeldFrom(ImGuiMouseButton_Left, hovered);
    const bool right = gui::isHeldFrom(ImGuiMouseButton_Right, hovered);
    const bool middle = gui::isHeldFrom(ImGuiMouseButton_Middle, hovered);
    const bool flying = camera.mode == SceneMode::k3D && right;
    if (flying) {
        camera.look(delta);
        glm::vec3 direction{0.0F};
        direction.x =
            static_cast<float>(ImGui::IsKeyDown(ImGuiKey_D)) - static_cast<float>(ImGui::IsKeyDown(ImGuiKey_A));
        direction.y =
            static_cast<float>(ImGui::IsKeyDown(ImGuiKey_E)) - static_cast<float>(ImGui::IsKeyDown(ImGuiKey_Q));
        direction.z =
            static_cast<float>(ImGui::IsKeyDown(ImGuiKey_W)) - static_cast<float>(ImGui::IsKeyDown(ImGuiKey_S));
        camera.fly(direction, io.DeltaTime, io.KeyShift);
    }
    if (middle) {
        camera.pan(delta, picture.size.y);
    }
    if (io.KeyAlt && left && !state.sceneDrag) {
        if (camera.mode == SceneMode::k3D) {
            camera.orbit(delta);
        } else {
            camera.pan(delta, picture.size.y);
        }
    }
    if (hovered && io.MouseWheel != 0.0F) {
        camera.dolly(io.MouseWheel);
    }
    return flying;
}

/// @return The step of the history @p drag makes: "Move 'ship'", "Rotate 3 nodes".
std::string dragLabel(GizmoTool tool, const plugins::capsule::Capsule& capsule, const SceneDrag& drag) {
    const char* verb = "Scale";
    if (tool == GizmoTool::kMove) {
        verb = "Move";
    } else if (tool == GizmoTool::kRotate) {
        verb = "Rotate";
    }
    if (!drag.followers.empty()) {
        return std::format("{} {} nodes", verb, drag.followers.size() + 1);
    }
    const std::uint32_t node = drag.node.value_or(0);
    const std::string name = node == 0 || node >= capsule.getNodes().size()
                                 ? std::filesystem::path{capsule.getPath()}.stem().string()
                                 : std::next(capsule.getNodes().begin(), node)->name;
    return std::format("{} '{}'", verb, name);
}

/// @brief Ends the drag: while editing, writes the entity's Transform to its node and respawns the scene.
void endDrag(EditorState& state) {
    const std::optional<SceneDrag> drag = std::exchange(state.sceneDrag, std::nullopt);
    if (!drag || !drag->node || state.play.isPlaying()) {
        return;
    }
    plugins::capsule::Capsule* capsule = editCapsule(state);
    if (capsule == nullptr || *drag->node >= capsule->getNodes().size()) {
        return;
    }
    ecs::Components& components = state.world->getComponents();
    const auto writeBack = [&](const std::uint32_t node, const ecs::Entity entity) {
        if (node >= capsule->getNodes().size()) {
            return;
        }
        plugins::capsule::ComponentValues& values = capsule->editNode(node).values;
        const auto write = [&]<typename Local>(const Local* moved) {
            if (moved == nullptr) {
                return;
            }
            Local written = *moved;
            if (isHeldRoot(state, node)) {  // shown at the origin, wherever its capsule says it is
                const auto* own = values.get<Local>(components);
                written.position = own != nullptr ? own->position : written.position;
            }
            values.set(components, written);
        };
        if (drag->spatial) {
            write(components.get<transform::Transform3D>(entity));
        } else {
            write(components.get<transform::Transform2D>(entity));
        }
    };
    writeBack(*drag->node, drag->entity);
    for (const SceneFollower& follower : drag->followers) {
        writeBack(follower.node, follower.entity);
    }
    scene::respawn(*state.world, capsule->getId());
    state.markEditedUnsaved(dragLabel(state.gizmoTool, *capsule, *drag));
}

/// @brief In GizmoPivot::kCenter with other nodes moving along, gives @p drag the center of their local positions to
/// turn and scale them around.
void setCenter(const EditorState& state, SceneDrag& drag) {
    if (state.gizmoPivot != GizmoPivot::kCenter || drag.followers.empty()) {
        return;
    }
    const auto count = static_cast<float>(drag.followers.size() + 1);
    if (drag.spatial) {
        glm::vec3 sum = drag.start3D.position;
        for (const SceneFollower& follower : drag.followers) {
            sum += follower.start3D.position;
        }
        drag.center3D = sum / count;
        return;
    }
    glm::vec2 sum = drag.start2D.position;
    for (const SceneFollower& follower : drag.followers) {
        sum += follower.start2D.position;
    }
    drag.center2D = sum / count;
}

/// @brief Moves the node the gizmo drags to where @p mouse takes it, and the other selected nodes by as much.
void moveDragged(EditorState& state, const SceneDrag& drag, glm::vec2 mouse) {
    ecs::Components& components = state.world->getComponents();
    const glm::vec2 moved = mouse - glm::vec2{drag.startX, drag.startY};
    if (drag.spatial) {
        const transform::Transform3D leader = scene::dragGizmo(state.gizmoTool, drag.handle, drag.start3D, moved);
        // Around a center, the dragged node turns around it too, as the others do.
        static_cast<void>(components.add(
            drag.entity,
            drag.center3D ? scene::followGizmo(drag.start3D, leader, drag.start3D, drag.center3D) : leader));
        for (const SceneFollower& follower : drag.followers) {
            static_cast<void>(components.add(
                follower.entity, scene::followGizmo(drag.start3D, leader, follower.start3D, drag.center3D)));
        }
        return;
    }
    const transform::Transform2D leader = scene::dragGizmo2D(state.gizmoTool, drag.handle, drag.start2D, moved);
    static_cast<void>(components.add(
        drag.entity, drag.center2D ? scene::followGizmo2D(drag.start2D, leader, drag.start2D, drag.center2D) : leader));
    for (const SceneFollower& follower : drag.followers) {
        static_cast<void>(components.add(follower.entity,
                                         scene::followGizmo2D(drag.start2D, leader, follower.start2D, drag.center2D)));
    }
}

/// @brief Selects what is under the mouse in @p picture: a click on the instance selected already goes inside it.
void clickPicture(EditorState& state, const Picture& picture) {
    const glm::vec2 pixels = picture.toPixels(ImGui::GetIO().MousePos);
    std::optional<ecs::Entity> hit;
    if (picture.view3D) {
        hit = scene::pick3D(*state.world, *picture.view3D, pixels);
        const plugins::capsule::Capsule* capsule = state.play.isPlaying() ? nullptr : editCapsule(state);
        const auto node = hit && capsule != nullptr ? scene::nodeOfEntity(*state.world, *capsule, *hit) : std::nullopt;
        if (node && *node != 0 && node == state.selectedNode) {
            if (const auto root = scene::entityOfNode(*state.world, *capsule, *node)) {
                const auto under = scene::pickUnder3D(*state.world, *picture.view3D, pixels, *root);
                hit = under ? under : hit;
            }
        }
    } else if (picture.view2D) {
        hit = scene::pick2D(*state.world, *picture.view2D, pixels, kPickTolerance * picture.scale);
    }
    selectEntity(state, hit);
}

/// @brief The gizmo and the click: grabs a handle, drags it, or selects what is under the mouse.
void useGizmo(EditorState& state, const scene::SceneCamera& camera, const Picture& picture, bool hovered) {
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const ImGuiIO& io = ImGui::GetIO();
    const glm::vec2 mouse{io.MousePos.x, io.MousePos.y};
    const std::optional<Selection> selection = selectionOf(state);
    std::size_t count = 0;
    // The root of an actor alone has nowhere to go: it turns and scales only.
    const bool held = selection && isHeldRoot(state, selection->node) && state.gizmoTool == GizmoTool::kMove;
    const auto handles = selection && selection->movable && !held
                             ? handlesOf(camera, picture, placeOf(state, *selection, picture.view3D.has_value()), count)
                             : std::nullopt;
    const std::span<const GizmoHandle> shown =
        handles ? std::span{handles->data(), count} : std::span<const GizmoHandle>{};
    std::optional<std::uint8_t> hot =
        state.sceneDrag ? std::optional{state.sceneDrag->handle.axis} : scene::hitGizmo(shown, mouse, kHandleTolerance);
    if (!hovered && !state.sceneDrag) {
        hot.reset();
    }
    drawGizmo(list, state.gizmoTool, shown, hot);

    const ecs::Components& components = state.world->getComponents();
    if (state.sceneDrag) {
        moveDragged(state, *state.sceneDrag, mouse);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            endDrag(state);
        }
        return;
    }
    if (!hovered || io.KeyAlt || !ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        return;
    }
    if (hot && selection) {
        SceneDrag drag{.entity = selection->entity,
                       .handle = *std::next(shown.begin(), *hot),
                       .spatial = picture.view3D.has_value(),
                       .startX = mouse.x,
                       .startY = mouse.y,
                       .node = selection->node,
                       .followers = followersOf(state, *selection, picture.view3D.has_value())};
        const auto* local3D = components.get<transform::Transform3D>(selection->entity);
        const auto* local2D = components.get<transform::Transform2D>(selection->entity);
        if (drag.spatial && local3D != nullptr) {
            drag.start3D = *local3D;
            setCenter(state, drag);
            state.sceneDrag = drag;
        } else if (!drag.spatial && local2D != nullptr) {
            drag.start2D = *local2D;
            setCenter(state, drag);
            state.sceneDrag = drag;
        }
        return;
    }
    clickPicture(state, picture);
}

/// @brief Holds the material @p path over the picture: the model under the mouse wears it already.
void holdMaterial(EditorState& state, const Picture& picture, const std::string& path) {
    const plugins::capsule::Capsule* capsule = editCapsule(state);
    if (capsule == nullptr || !picture.view3D) {
        return;
    }
    const auto hit = scene::pick3D(*state.world, *picture.view3D, picture.toPixels(ImGui::GetIO().MousePos));
    const auto node = hit ? scene::nodeOfEntity(*state.world, *capsule, *hit) : std::nullopt;
    // The entity that gets it: for something inside an instance, the instance itself.
    if (const auto entity = node ? scene::entityOfNode(*state.world, *capsule, *node) : std::nullopt) {
        static_cast<void>(tryMaterial(state, *entity, path));
    }
}

/// @brief A file dropped from the Assets panel on the picture: placed under the root of the scene being edited, at the
/// point under the mouse, and selected (placeAsset()); a material goes to the model under the mouse.
void acceptAssetDrop(EditorState& state, const scene::SceneCamera& camera, const Picture& picture) {
    if (state.play.isPlaying() || !ImGui::BeginDragDropTarget()) {
        return;
    }
    std::string dropped;
    if (const ImGuiPayload* payload =
            ImGui::AcceptDragDropPayload(kAssetPayload, ImGuiDragDropFlags_AcceptBeforeDelivery)) {
        dropped.assign(static_cast<const char*>(payload->Data), static_cast<std::size_t>(payload->DataSize));
        if (!payload->IsDelivery()) {
            if (std::filesystem::path{dropped}.extension() == ".material") {
                holdMaterial(state, picture, core::asset::normalizePath(std::filesystem::path{dropped}));
            }
            dropped.clear();
        }
    }
    ImGui::EndDragDropTarget();  // it empties the payload it delivered
    if (dropped.empty()) {
        return;
    }
    if (panels::editedCapsule(std::as_const(state)) == nullptr) {
        state.refuse("Open a scene first: a file is placed in one");
        return;
    }
    const std::string path = core::asset::normalizePath(std::filesystem::path{dropped});
    const glm::vec2 pixels = picture.toPixels(ImGui::GetIO().MousePos);
    if (std::filesystem::path{path}.extension() == ".material") {
        settleMaterial(state, true);  // the scene changes, and what it shows follows
        state.selectNodes({});        // the model itself, not what is inside it
        selectEntity(state, picture.view3D ? scene::pick3D(*state.world, *picture.view3D, pixels) : std::nullopt);
        if (!state.selectedNode) {
            state.refuse("Drop a material on a model");
            return;
        }
        placeAsset(state, path, {.parent = *state.selectedNode});
        return;
    }
    scene::Placement where;
    if (picture.view3D) {
        where.at3D = scene::groundUnder(picture.view3D->screenToRay(pixels), camera);
    } else if (picture.view2D) {
        where.at2D = picture.view2D->screenToWorld(pixels);
    }
    placeAsset(state, path, {}, placeInRoot(state, where),
               picture.view3D ? scene::ObjectWorld::k3D : scene::ObjectWorld::k2D);
}

/// @brief W, E, R pick the tool and F frames the selection, while the panel has the keyboard.
void useKeys(EditorState& state, scene::SceneCamera& camera, bool flying) {
    if (flying || !ImGui::IsWindowFocused() || ImGui::GetIO().WantTextInput) {
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_W, false)) {
        state.gizmoTool = GizmoTool::kMove;
    } else if (ImGui::IsKeyPressed(ImGuiKey_E, false)) {
        state.gizmoTool = GizmoTool::kRotate;
    } else if (ImGui::IsKeyPressed(ImGuiKey_R, false)) {
        state.gizmoTool = GizmoTool::kScale;
    }
    if (!ImGui::IsKeyPressed(ImGuiKey_F, false)) {
        return;
    }
    if (const std::optional<Selection> selection = selectionOf(state)) {
        const std::optional<scene::Extent> extent = scene::extentOf(*state.world, selection->entity);
        const auto* flat = state.world->getComponents().get<transform::GlobalTransform2D>(selection->entity);
        if (camera.mode == SceneMode::k3D && extent) {
            camera.frame(extent->center, extent->radius);
        } else if (camera.mode == SceneMode::k2D && flat != nullptr) {
            camera.frame(glm::vec3{flat->position, 0.0F}, 0.0F);
        }
    }
}

/// @brief The Pivot / Center button, as Unity's: around what the gizmo turns and scales several selected nodes.
void drawPivotButton(EditorState& state) {
    const bool center = state.gizmoPivot == GizmoPivot::kCenter;
    const std::string label = std::string{center ? kCenterIcon : kPivotIcon} + (center ? "  Center" : "  Pivot");
    if (ImGui::Button(label.c_str())) {
        state.gizmoPivot = center ? GizmoPivot::kPivot : GizmoPivot::kCenter;
        state.sceneDrag.reset();
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip(center ? "Center: the gizmo sits at the center of the selected nodes, which turn and scale around "
                              "it as one (click for Pivot)"
                            : "Pivot: the gizmo sits on the node, and each selected node turns and scales around its "
                              "own origin (click for Center)");
    }
}

/// @brief The row over the picture: 2D or 3D, and the tool.
void drawToolRow(EditorState& state, scene::SceneCamera& camera) {
    // From where the content starts, below the tab bar: SetCursorPos() alone counts from the window's top edge.
    const ImVec2 start = ImGui::GetCursorStartPos();
    ImGui::SetCursorPos(ImVec2{start.x + 8.0F, start.y + 6.0F});
    if (ImGui::RadioButton("2D", camera.mode == SceneMode::k2D)) {
        camera.mode = SceneMode::k2D;
        state.sceneDrag.reset();
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("3D", camera.mode == SceneMode::k3D)) {
        camera.mode = SceneMode::k3D;
        state.sceneDrag.reset();
    }
    ImGui::SameLine(0.0F, 18.0F);
    if (ImGui::RadioButton("Move (W)", state.gizmoTool == GizmoTool::kMove)) {
        state.gizmoTool = GizmoTool::kMove;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Rotate (E)", state.gizmoTool == GizmoTool::kRotate)) {
        state.gizmoTool = GizmoTool::kRotate;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Scale (R)", state.gizmoTool == GizmoTool::kScale)) {
        state.gizmoTool = GizmoTool::kScale;
    }
    ImGui::SameLine(0.0F, 18.0F);
    drawPivotButton(state);
    ImGui::SameLine(0.0F, 18.0F);
    drawViewButton(state);
    ImGui::SameLine(0.0F, 18.0F);
    gui::textDisabled(camera.mode == SceneMode::k3D
                          ? "right mouse + WASD/QE: fly, middle: pan, Alt + left: orbit, wheel: closer, F: frame"
                          : "middle mouse or Alt + left: pan, wheel: zoom, F: frame");
}

/// @return The lines drawn over the 3D world: the grid, the gizmos of the lights, what the selected cameras see, and
/// while playing the skeleton of the selected entity, as its animator poses it.
std::vector<contract::renderer::Lines3D> linesOf(const EditorState& state,
                                                 const contract::renderer::IRenderer& renderer,
                                                 const scene::SceneCamera& camera, bool alone) {
    std::vector<contract::renderer::Lines3D> lines;
    if (state.showGrid) {
        lines = gridAround(camera, alone ? scene::kIsolatedOrigin3D : glm::vec3{0.0F});
    }
    std::ranges::move(scene::lightGizmos(*state.world), std::back_inserter(lines));
    std::ranges::move(cameraLines(state, renderer), std::back_inserter(lines));
    if (state.play.isPlaying()) {
        std::ranges::move(anim::boneLines(*state.world, state.selected), std::back_inserter(lines));
    }
    return lines;
}
}  // namespace

void drawSceneView(EditorState& state, contract::renderer::IRenderer& renderer, scene::SceneCamera& camera,
                   PreviewSlot slot) {
    const bool alone = slot == PreviewSlot::kActor;
    drawToolRow(state, camera);
    ImGui::Dummy(ImVec2{0.0F, 4.0F});
    ImGui::SetCursorPosX(ImGui::GetCursorStartPos().x);
    const ImVec2 available = ImGui::GetContentRegionAvail();
    if (available.x < 1.0F || available.y < 1.0F) {
        ImGui::Dummy(ImVec2{0.0F, 0.0F});
        return;
    }
    const float scale = ImGui::GetIO().DisplayFramebufferScale.x;
    const glm::uvec2 size{toPixels(available.x, scale),
                          toPixels(available.y, ImGui::GetIO().DisplayFramebufferScale.y)};
    contract::renderer::ScenePreview preview{.view = camera.view2D(scale), .size = size};
    Picture picture{.corner = ImGui::GetCursorScreenPos(), .size = available, .scale = scale};
    if (camera.mode == SceneMode::k3D && renderer.supports3D()) {
        preview.view3D = camera.view3D();
        preview.lines = linesOf(state, renderer, camera, alone);
        preview.world2D = false;
        const std::optional<ecs::Entity> anchor =
            state.prefab ? std::optional{state.prefab->anchor} : std::optional<ecs::Entity>{};
        preview.lighting = scene::lightingOf(state.editorLight, *state.world, alone ? anchor : std::nullopt, anchor);
        picture.view3D.emplace(*preview.view3D, glm::vec2{0.0F}, size);
    } else {
        picture.view2D.emplace(preview.view, glm::vec2{0.0F}, size);
    }
    const contract::renderer::TextureId texture = showPreview(state, renderer, slot, std::move(preview));
    if (texture == contract::renderer::TextureId{}) {
        ImGui::Dummy(available);
        return;
    }
    allowNotice();
    ImGui::Image(ImTextureRef{gui::toImGuiTexture(texture)}, available);
    const std::optional<CameraInset> inset = findCameraInset(state, renderer, picture);
    const bool hovered = ImGui::IsItemHovered() && !(inset && inset->isUnder(ImGui::GetIO().MousePos));
    if (hovered && (ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsMouseClicked(ImGuiMouseButton_Middle))) {
        ImGui::SetWindowFocus();  // the keys (WASD, F, W/E/R) then reach this panel
    }
    acceptAssetDrop(state, camera, picture);
    if (!state.play.isPlaying() && !state.getEdited()) {
        offerScene(state);  // the camera still moves: the scripts may have placed things
    }
    const bool flying = moveCamera(state, camera, picture, hovered);
    useKeys(state, camera, flying);
    if (!flying) {
        useEditKeys(state);
    }
    drawColliders(state, picture);
    drawCameraFrames(state, renderer, picture);
    useGizmo(state, camera, picture, hovered);
    if (inset) {
        drawCameraInset(state, renderer, *inset);
    }
}

void drawScenePanel(EditorState& state, contract::renderer::IRenderer& renderer) {
    if (!state.showScene) {
        state.sceneDrag.reset();
        return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.0F, 0.0F});
    const bool visible =
        ImGui::Begin("Scene", &state.showScene, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    if (!visible) {
        ImGui::End();
        return;
    }
    if (state.prefab && !state.focusActor && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
        editScene(state);  // the user clicked this tab: the scene is edited now, not the actor
    }
    drawSceneView(state, renderer, state.sceneCamera, PreviewSlot::kScene);
    ImGui::End();
}

}  // namespace aylo::editor::panels
