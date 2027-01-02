/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorState
*/

#include "EditorState.hpp"

#include <algorithm>
#include <chrono>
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
#include <variant>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/EditorSession.hpp"
#include "editor/anim/AnimationDebug.hpp"
#include "editor/gui/GuiContext.hpp"
#include "editor/gui/GuiInput.hpp"
#include "editor/gui/Theme.hpp"
#include "editor/panels/AssetKind.hpp"
#include "editor/scene/Picking.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/Animator.hpp"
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
    selectedBone.clear();
    activeChange.reset();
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

void EditorState::showGameInFront() noexcept {
    constexpr int kFrames = 2;  // a tab comes in front the frame after its panel has the focus
    showGame = true;
    framesToGame = kFrames;
    framesToFront = 0;  // the Scene panel would take it back
}

void EditorState::selectInner(const std::uint32_t instance, const std::span<const std::uint32_t> path) {
    selectNodes(std::array{instance});
    if (const auto edited = getEdited(); edited && !path.empty()) {
        selectedInner = InnerSelection{.capsule = *edited, .instance = instance, .path = {path.begin(), path.end()}};
    }
}

std::optional<scene::PickedNode> EditorState::getSelectedInner() const {
    if (!selectedInner || selectedInner->capsule != getEdited() || selectedInner->instance != selectedNode) {
        return std::nullopt;
    }
    return scene::PickedNode{.node = selectedInner->instance, .path = selectedInner->path};
}

std::optional<ecs::Entity> EditorState::getSelectedInnerEntity() const {
    const auto inner = getSelectedInner();
    const auto edited = getEdited();
    const auto* capsules = std::as_const(*world).getResources().get<plugins::capsule::Capsules>();
    if (!inner || !edited || capsules == nullptr) {
        return std::nullopt;
    }
    const auto* capsule = capsules->find(*edited);
    return capsule != nullptr ? scene::entityOfPicked(*world, *capsules, *capsule, *inner) : std::nullopt;
}

std::optional<ecs::Entity> EditorState::getSelectedEntity() const {
    if (play.isPlaying()) {
        return world->isAlive(selected) ? std::optional{selected} : std::nullopt;
    }
    if (const auto inner = getSelectedInnerEntity()) {
        return inner;
    }
    const auto* capsules = std::as_const(*world).getResources().get<plugins::capsule::Capsules>();
    const auto edited = getEdited();
    if (!edited || !selectedNode || capsules == nullptr) {
        return std::nullopt;
    }
    const auto* capsule = capsules->find(*edited);
    return capsule != nullptr ? scene::entityOfNode(*world, *capsule, *selectedNode) : std::nullopt;
}

std::optional<AnimatedSelection> EditorState::getSelectedAnimated() const {
    const std::optional<ecs::Entity> entity = getSelectedEntity();
    const ecs::Entity animated = entity ? anim::animatedOf(*world, *entity) : ecs::Entity{};
    if (animated == ecs::Entity{}) {
        return std::nullopt;
    }
    AnimatedSelection found{.graph = world->getComponents().get<plugins::animation::Animator>(animated)->graph,
                            .file = anim::previewFileOf(*world, animated)};
    if (play.isPlaying()) {
        found.playing = animated;
        return found;
    }
    found.capsule = getEdited();
    found.node = selectedNode;
    if (const auto inner = getSelectedInner()) {
        found.inner = inner->path;
    }
    return found;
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
    if (inspectorLock || (inspectedAsset == path && inspectedKind == kind)) {
        return;
    }
    inspectedAsset = path;
    inspectedKind = kind;
    inspectedMaterial = kind == panels::AssetKind::kMaterial ? path : std::string{};
    materialUnsaved = false;
    materialError.clear();
}

void EditorState::inspectNoAsset() {
    if (inspectorLock) {
        return;
    }
    inspectedAsset.clear();
    inspectedMaterial.clear();
}

void EditorState::lockInspector() {
    const auto edited = getEdited();
    const auto* capsules = world->getResources().get<plugins::capsule::Capsules>();
    const plugins::capsule::Capsule* capsule = edited && capsules != nullptr ? capsules->find(*edited) : nullptr;
    if (!inspectedAsset.empty()) {
        inspectorLock = LockedAsset{};
    } else if (play.isPlaying()) {
        if (!selected.isNull()) {
            inspectorLock = selected;
        }
    } else if (edited && capsule != nullptr && selectedNode && *selectedNode < capsule->getNodes().size()) {
        inspectorLock = LockedNode{.capsule = *edited,
                                   .node = *selectedNode,
                                   .version = capsule->getVersion(),
                                   .path = capsule->getNodePath(*selectedNode)};
    }
}

void EditorState::unlockInspector() {
    const bool onAsset = inspectorLock && std::holds_alternative<LockedAsset>(*inspectorLock);
    inspectorLock.reset();
    if (onAsset && selectedNode) {
        inspectNoAsset();
    }
}

std::optional<std::uint32_t> EditorState::resolveInspectedNode() {
    if (!inspectorLock) {
        return selectedNode;
    }
    auto* locked = std::get_if<LockedNode>(&*inspectorLock);
    const auto* capsules = world->getResources().get<plugins::capsule::Capsules>();
    if (locked == nullptr || capsules == nullptr || getEdited() != locked->capsule) {
        return std::nullopt;
    }
    const plugins::capsule::Capsule* capsule = capsules->find(locked->capsule);
    if (capsule == nullptr) {
        inspectorLock.reset();
        return selectedNode;
    }
    if (capsule->getVersion() != locked->version) {
        // By its path; one renamed kept its place, one moved is the one just selected in its new place.
        std::optional<std::uint32_t> found = capsule->findNode(locked->path);
        const std::size_t slash = locked->path.rfind('/');
        const std::string_view name = std::string_view{locked->path}.substr(slash == std::string::npos ? 0 : slash + 1);
        if (!found && selectedNode && *selectedNode < capsule->getNodes().size() &&
            (*selectedNode == locked->node ||
             std::next(capsule->getNodes().begin(), static_cast<std::ptrdiff_t>(*selectedNode))->name == name)) {
            found = selectedNode;
        }
        if (!found) {
            inspectorLock.reset();
            return selectedNode;
        }
        locked->node = *found;
        locked->version = capsule->getVersion();
    }
    locked->path = capsule->getNodePath(locked->node);  // the Inspector itself renames it with no new version
    return locked->node;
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
    graphChangedAt = std::chrono::steady_clock::now();
}

void EditorState::markEditedRestored() {
    keptChanged = true;
    if (const auto edited = getEdited(); edited && !isEditedUnsaved()) {
        unsaved.push_back(*edited);
    }
}

std::string_view EditorState::getUnsavedDocument() const noexcept {
    if (materialUnsaved) {
        return "the material in the Inspector";
    }
    if (!unsavedEffects.empty()) {
        return "the particle effect in the Particles panel";
    }
    return unsavedGraphs.empty() ? std::string_view{} : "the graph in the Animator panel";
}

void EditorState::refuse(std::string reason) {
    status = std::move(reason);
    session->toasts.add(status, gui::Tone::kWarning);
}

void EditorState::notify(std::string news) {
    status = std::move(news);
    session->toasts.add(status, gui::Tone::kSuccess);
}

void EditorState::markEditedSaved() {
    keptChanged = true;
    if (const auto edited = getEdited()) {
        std::erase(unsaved, *edited);
        history.markSaved(*edited);
    }
}

}  // namespace aylo::editor
