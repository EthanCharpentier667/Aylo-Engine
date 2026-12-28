/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorState
*/

#include "EditorState.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/EditorSession.hpp"
#include "editor/gui/GuiContext.hpp"
#include "editor/gui/GuiInput.hpp"
#include "editor/panels/AssetKind.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"

namespace aylo::editor {

EditorState::EditorState(ecs::App& app, const std::filesystem::path& layoutFile, std::shared_ptr<EditorSession> session)
    : session{std::move(session)},
      app{&app},
      world{&app.getWorld()},
      context{std::make_unique<gui::GuiContext>(layoutFile)},
      input{std::make_shared<gui::GuiInput>(context->get())},
      assets{plugins::assetDirectoryOf(app.getWorld().getResources())},
      scripts{assets.empty() ? std::filesystem::path{} : assets.parent_path() / "scripts"},
      console{this->session->console},
      supervisor{this->session->supervisor.get()},
      clients{this->session->clients.get()},
      serverPanel{this->session->serverPanel} {
    if (!assets.empty() && serverPanel.gameDirectory.front() == '\0') {
        const std::string game = assets.parent_path().string();
        const std::size_t length = std::min(game.size(), serverPanel.gameDirectory.size() - 1);
        std::copy_n(game.begin(), length, serverPanel.gameDirectory.begin());
    }
}

std::optional<plugins::capsule::CapsuleId> EditorState::getEdited() const noexcept {
    return prefab ? std::optional{prefab->capsule} : scene;
}

const scene::SceneCamera& EditorState::getEditCamera() const {
    const auto view = prefab ? actorViews.find(prefab->capsule) : actorViews.end();
    return view != actorViews.end() ? view->second.camera : sceneCamera;
}

std::vector<std::uint32_t> EditorState::getSelectedNodes() const {
    const auto edited = getEdited();
    const auto* capsules = world->getResources().get<plugins::capsule::Capsules>();
    const plugins::capsule::Capsule* capsule = edited && capsules != nullptr ? capsules->find(*edited) : nullptr;
    if (capsule == nullptr || !selectedNode || *selectedNode >= capsule->getNodes().size()) {
        return {};
    }
    std::vector<std::uint32_t> nodes{*selectedNode};
    if (alsoSelected && edited == alsoSelected->capsule && alsoSelected->version == capsule->getVersion()) {
        for (const std::uint32_t node : alsoSelected->nodes) {
            if (node < capsule->getNodes().size() && std::ranges::find(nodes, node) == nodes.end()) {
                nodes.push_back(node);
            }
        }
    }
    return nodes;
}

void EditorState::selectNodes(std::span<const std::uint32_t> nodes) {
    alsoSelected.reset();
    selectedInner.reset();
    if (nodes.empty()) {
        selectedNode.reset();
        return;
    }
    selectedNode = nodes.front();
    const auto edited = getEdited();
    const auto* capsules = world->getResources().get<plugins::capsule::Capsules>();
    const plugins::capsule::Capsule* capsule = edited && capsules != nullptr ? capsules->find(*edited) : nullptr;
    if (edited && capsule != nullptr && nodes.size() > 1) {
        alsoSelected = NodeSelection{
            .capsule = *edited, .version = capsule->getVersion(), .nodes = {std::next(nodes.begin()), nodes.end()}};
    }
}

void EditorState::selectInner(const std::uint32_t instance, const std::span<const std::uint32_t> path) {
    selectNodes(std::array{instance});
    if (const auto edited = getEdited(); edited && !path.empty()) {
        selectedInner = InnerSelection{.capsule = *edited, .instance = instance, .path = {path.begin(), path.end()}};
    }
}

bool EditorState::isEditedUnsaved() const noexcept {
    const auto edited = getEdited();
    return edited && std::ranges::find(unsaved, *edited) != unsaved.end();
}

void EditorState::markEditedUnsaved(const std::string_view label) {
    if (const auto edited = getEdited()) {
        history.changed(*edited, label, ++editClock);
    }
    markEditedRestored();
}

void EditorState::inspectAsset(const std::string& path, panels::AssetKind kind) {
    if (inspectedAsset == path && inspectedKind == kind) {
        return;
    }
    inspectedAsset = path;
    inspectedKind = kind;
    inspectedMaterial = kind == panels::AssetKind::kMaterial ? path : std::string{};
    materialUnsaved = false;
    materialError.clear();
}

void EditorState::inspectNoAsset() {
    inspectedAsset.clear();
    inspectedMaterial.clear();
}

void EditorState::markMaterialChanged(const std::string_view label) {
    materialHistory.changed(core::asset::AssetId::fromPath(inspectedMaterial), label, ++editClock);
    materialUnsaved = true;
}

void EditorState::markEffectChanged(const core::asset::AssetId id, const std::string_view label) {
    effectHistory.changed(id, label, ++editClock);
    if (std::ranges::find(unsavedEffects, id) == unsavedEffects.end()) {
        unsavedEffects.push_back(id);
    }
}

void EditorState::markGraphChanged(const core::asset::AssetId id, const std::string_view label) {
    graphHistory.changed(id, label, ++editClock);
    if (std::ranges::find(unsavedGraphs, id) == unsavedGraphs.end()) {
        unsavedGraphs.push_back(id);
    }
}

void EditorState::markEditedRestored() {
    keptChanged = true;
    if (const auto edited = getEdited(); edited && !isEditedUnsaved()) {
        unsaved.push_back(*edited);
    }
}

void EditorState::markEditedSaved() {
    keptChanged = true;
    if (const auto edited = getEdited()) {
        std::erase(unsaved, *edited);
        history.markSaved(*edited);
    }
}

}  // namespace aylo::editor
