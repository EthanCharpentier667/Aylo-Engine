/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** KeptEditorPanels
*/

#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Panels.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/EditorState.hpp"
#include "editor/scene/Isolation.hpp"
#include "editor/scene/KeptEditor.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"

namespace aylo::editor::panels {
namespace {
namespace capsule = plugins::capsule;

/// @brief Says @p line in the Console, or on the status line when there is none.
void tell(EditorState& state, std::string_view line) {
    if (state.console) {
        state.console->addLine(line);
    } else {
        state.status = line;
    }
}

/// @return The path of the capsule @p id, or "" when the capsules do not know it.
std::string pathOf(const capsule::Capsules& capsules, const std::optional<capsule::CapsuleId>& id) {
    const capsule::Capsule* found = id ? capsules.find(*id) : nullptr;
    return found != nullptr ? std::string{found->getPath()} : std::string{};
}

/// @brief Keeps the unsaved capsules as text, again only if one changed or was saved since.
void keepUnsaved(EditorState& state, const capsule::Capsules& capsules, scene::KeptEditor& kept) {
    if (!state.keptChanged && kept.unsaved.size() == state.unsaved.size()) {
        return;
    }
    state.keptChanged = false;
    kept.unsaved.clear();
    for (const capsule::CapsuleId id : state.unsaved) {
        if (const capsule::Capsule* unsaved = capsules.find(id)) {
            kept.unsaved.push_back(scene::keepCapsule(*unsaved, state.world->getComponents(), capsules));
        }
    }
}

/// @brief Opens the actor tabs @p kept lists, then shows the one it showed, or the scene.
void restoreActors(EditorState& state, const scene::KeptEditor& kept) {
    for (const std::string& actor : kept.actors) {
        openPrefab(state, actor);
        if (std::ranges::none_of(
                state.actors, [&](const capsule::CapsuleId id) { return id == capsule::CapsuleId::fromPath(actor); })) {
            tell(state, std::format("The actor {} could not be opened again: {}", actor, state.status));
        }
    }
    if (!kept.shown.empty() && std::ranges::find(kept.actors, kept.shown) != kept.actors.end()) {
        openPrefab(state, kept.shown);
    } else if (state.prefab) {  // the tabs are open, the scene in front
        scene::endIsolation(*state.world, *state.prefab);
        state.prefab.reset();
        state.selectedNode = state.scene ? std::optional<std::uint32_t>{0} : std::nullopt;
    }
}

/// @brief Has the panels show the world, and the Assets panel its folder, as @p kept says.
void restoreView(EditorState& state, const scene::KeptView& kept) {
    state.editorLight = kept.light;
    state.showGrid = kept.showGrid;
    state.showCameraInset = kept.showCameraInset;
    state.showColliders = kept.showColliders;
    state.showAllColliders = kept.showAllColliders;
    state.showBones = kept.showBones;
    state.autoSaveGraphs = kept.autoSaveGraphs;
    state.assetRoot = kept.inScripts ? AssetRoot::kScripts : AssetRoot::kAssets;
    state.assetFolder = kept.folder;
}

/// @brief Selects the nodes @p kept names in the capsule edited, if it is the one they were in.
void restoreSelection(EditorState& state, const capsule::Capsules& capsules, const scene::KeptSelection& kept) {
    const std::optional<capsule::CapsuleId> edited = state.getEdited();
    const capsule::Capsule* capsule = edited ? capsules.find(*edited) : nullptr;
    if (capsule == nullptr || kept.capsule.empty() || capsule->getPath() != kept.capsule) {
        return;
    }
    std::vector<std::string> missing;
    const std::vector<std::uint32_t> nodes = scene::findSelection(*capsule, kept, missing);
    for (const std::string& node : missing) {
        tell(state, std::format("The node {} of {} is gone: it is no longer selected", node, kept.capsule));
    }
    if (!nodes.empty()) {
        state.selectNodes(nodes);
    }
}
}  // namespace

void keepEditor(EditorState& state) {
    const auto* capsules = state.world->getResources().get<capsule::Capsules>();
    if (capsules == nullptr || state.play.isPlaying()) {
        return;
    }
    scene::KeptEditor& kept = state.session->kept ? *state.session->kept : state.session->kept.emplace();
    kept.scene = pathOf(*capsules, state.scene);
    kept.actors.clear();
    for (const capsule::CapsuleId id : state.actors) {
        if (std::string path = pathOf(*capsules, id); !path.empty()) {
            kept.actors.push_back(std::move(path));
        }
    }
    kept.shown = state.prefab ? pathOf(*capsules, state.prefab->capsule) : std::string{};
    const std::optional<capsule::CapsuleId> edited = state.getEdited();
    const capsule::Capsule* capsule = edited ? capsules->find(*edited) : nullptr;
    kept.selection =
        capsule != nullptr ? scene::keepSelection(*capsule, state.getSelectedNodes()) : scene::KeptSelection{};
    kept.camera = state.sceneCamera;
    kept.gizmoTool = state.gizmoTool;
    kept.views = state.actorViews;
    kept.view = {.light = state.editorLight,
                 .showGrid = state.showGrid,
                 .showCameraInset = state.showCameraInset,
                 .showColliders = state.showColliders,
                 .showAllColliders = state.showAllColliders,
                 .showBones = state.showBones,
                 .autoSaveGraphs = state.autoSaveGraphs,
                 .inScripts = state.assetRoot == AssetRoot::kScripts,
                 .folder = state.assetFolder};
    keepUnsaved(state, *capsules, kept);
    state.session->keptWriter.update(kept);
}

void restoreEditor(EditorState& state) {
    if (!state.session->kept) {
        return;
    }
    const scene::KeptEditor kept = *state.session->kept;
    state.sceneCamera = kept.camera;
    state.gizmoTool = kept.gizmoTool;
    state.actorViews = kept.views;
    restoreView(state, kept.view);
    scene::RestoredCapsules restored;
    {
        auto capsules = state.world->getResources().getMut<capsule::Capsules>();
        if (!capsules) {
            return;
        }
        restored = scene::restoreCapsules(kept.unsaved, state.world->getComponents(), *capsules);
    }
    for (const std::string& error : restored.errors) {
        tell(state, error);
    }
    for (const std::string& path : restored.restored) {
        const capsule::CapsuleId id = capsule::CapsuleId::fromPath(path);
        if (std::ranges::find(state.unsaved, id) == state.unsaved.end()) {
            state.unsaved.push_back(id);
        }
        scene::respawn(*state.world, id);
    }
    if (!kept.scene.empty()) {
        openScene(state, kept.scene);
        if (state.scene != capsule::CapsuleId::fromPath(kept.scene)) {
            tell(state, std::format("The scene {} could not be opened again: {}", kept.scene, state.status));
        }
    }
    restoreActors(state, kept);
    if (const auto* capsules = state.world->getResources().get<capsule::Capsules>()) {
        restoreSelection(state, *capsules, kept.selection);
    }
    state.keptChanged = true;
}

}  // namespace aylo::editor::panels
