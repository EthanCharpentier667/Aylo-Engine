/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ActorPanel
*/

#include <imgui.h>
#include <imgui_internal.h>

#include <format>
#include <optional>
#include <string>
#include <vector>

#include "Panels.hpp"
#include "ScenePreviews.hpp"
#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/EditorState.hpp"
#include "editor/scene/Isolation.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"

namespace aylo::editor::panels {

namespace capsule = plugins::capsule;

namespace {
constexpr ImVec2 kFirstSize{520.0F, 420.0F};  ///< The window's size the first time it opens.

/// @brief Draws the tab of the actor @p id; @return whether it asks to close.
bool drawActorTab(EditorState& state, contract::renderer::IRenderer& renderer, capsule::CapsuleId id) {
    const auto* capsules = state.world->getResources().get<plugins::capsule::Capsules>();
    const auto* shown = capsules != nullptr ? capsules->find(id) : nullptr;
    const std::string path = shown != nullptr ? std::string{shown->getPath()} : std::string{"(gone)"};
    const bool focusing = state.focusActor == id;
    if (focusing) {
        if (state.dockActor) {  // a new tab joins the Game panel's tabs
            const ImGuiWindow* game = ImGui::FindWindowByName("Game");
            if (game != nullptr && game->DockId != 0) {
                ImGui::SetNextWindowDockID(game->DockId, ImGuiCond_Always);
            }
        }
        ImGui::SetNextWindowFocus();
    }
    ImGui::SetNextWindowSize(kFirstSize, ImGuiCond_FirstUseEver);
    bool open = true;
    const std::string title = std::format("Actor - {}###Actor/{}", path, path);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.0F, 0.0F});
    const bool visible =
        ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    const bool active = state.prefab && state.prefab->capsule == id;
    if (visible && !active && !state.focusActor && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
        openPrefab(state, path);  // the user clicked this tab: it is the actor edited now
    }
    if (visible && state.prefab && state.prefab->capsule == id) {
        // An empty actor is in neither world yet: it opens in the one the Scene panel shows.
        scene::ActorView& view =
            state.actorViews.try_emplace(id, scene::ActorView{.camera = {.mode = state.sceneCamera.mode}})
                .first->second;
        scene::frameActor(*state.world, *state.prefab, view);
        drawSceneView(state, renderer, view.camera, PreviewSlot::kActor);
    }
    ImGui::End();
    return !open;
}
}  // namespace

void drawActorPanel(EditorState& state, contract::renderer::IRenderer& renderer) {
    const std::vector<capsule::CapsuleId> tabs = state.actors;  // a tab closing changes the list
    std::vector<capsule::CapsuleId> closed;
    for (const capsule::CapsuleId id : tabs) {
        if (drawActorTab(state, renderer, id)) {
            closed.push_back(id);
        }
    }
    state.focusActor.reset();
    state.dockActor = false;
    for (const capsule::CapsuleId id : closed) {
        closeActor(state, id);  // the tab's cross
    }
}

}  // namespace aylo::editor::panels
