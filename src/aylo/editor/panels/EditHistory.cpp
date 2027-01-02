/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditHistory
*/

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <format>
#include <optional>
#include <string>
#include <utility>

#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/EditorState.hpp"
#include "editor/panels/GraphEditor.hpp"
#include "editor/panels/Panels.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "editor/scene/Timeline.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsuleFiles.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/particle/ParticleEffect.hpp"
#include "plugins/particle/ParticleEffectAssets.hpp"
#include "plugins/shader/Material.hpp"
#include "plugins/shader/MaterialAssets.hpp"

namespace aylo::editor::panels {
namespace {
namespace animation = plugins::animation;
namespace capsule = plugins::capsule;
namespace particle = plugins::particle;
namespace shader = plugins::shader;

/// @brief A copy of a material or an effect: they are plain values.
constexpr auto kCopy = [](const auto& value) { return value; };

/// @brief What an undo or a redo acts on: the things the editor shows and edits.
enum class Document : std::uint8_t {
    kCapsule,   ///< The scene or actor being edited.
    kMaterial,  ///< The material the Inspector shows.
    kEffect,    ///< The particle effect the Particles panel shows.
    kGraph,     ///< The animation graph the Animator panel shows.
};

/// @brief The document whose step an undo or a redo takes back, and that step.
struct Target {
    Document document;
    scene::StepInfo step;
};

/// @return The capsule being edited, while editing; null: none, or playing.
const capsule::Capsule* editedCapsule(const EditorState& state) {
    const auto edited = state.getEdited();
    const auto* capsules = state.world->getResources().get<capsule::Capsules>();
    if (state.play.isPlaying() || !edited || capsules == nullptr) {
        return nullptr;
    }
    return capsules->find(*edited);
}

/// @return The id of the material the Inspector shows; none: it shows none.
std::optional<core::asset::AssetId> shownMaterial(const EditorState& state) {
    if (state.inspectedMaterial.empty()) {
        return std::nullopt;
    }
    return core::asset::AssetId::fromPath(state.inspectedMaterial);
}

/// @return The document shown whose next undo (or redo, @p redo) is the newest: the last step made, or undone, among
/// the scene, the material and the effect shown; none: none of them has one.
std::optional<Target> targetOf(const EditorState& state, bool redo) {
    std::optional<Target> best;
    const auto consider = [&best](Document document, std::optional<scene::StepInfo> step) {
        if (step && (!best || step->stamp > best->step.stamp)) {
            best = Target{.document = document, .step = *step};
        }
    };
    if (const capsule::Capsule* current = editedCapsule(state)) {
        const capsule::CapsuleId id = current->getId();
        consider(Document::kCapsule, redo ? state.history.nextRedo(id) : state.history.nextUndo(id));
    }
    if (const auto material = shownMaterial(state)) {
        consider(Document::kMaterial,
                 redo ? state.materialHistory.nextRedo(*material) : state.materialHistory.nextUndo(*material));
    }
    if (state.selectedEffect) {
        consider(Document::kEffect, redo ? state.effectHistory.nextRedo(*state.selectedEffect)
                                         : state.effectHistory.nextUndo(*state.selectedEffect));
    }
    if (state.selectedGraph) {
        consider(Document::kGraph, redo ? state.graphHistory.nextRedo(*state.selectedGraph)
                                        : state.graphHistory.nextUndo(*state.selectedGraph));
    }
    return best;
}

/// @return "Undone" or "Redone", with the step's label when it has one.
std::string doneText(bool redo, const scene::StepInfo& step) {
    const char* done = redo ? "Redone" : "Undone";
    return step.label.empty() ? std::string{done} : std::format("{}: {}", done, step.label);
}

/// @brief Takes the edited capsule back or forward, and keeps the selection on a node it still has.
void travelCapsule(EditorState& state, bool redo, const std::string& done) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr) {
        return;
    }
    const capsule::CapsuleId id = current->getId();
    const ecs::Components& components = state.world->getComponents();
    std::optional<capsule::Capsule> restored = redo ? state.history.redo(*current, components, ++state.editClock)
                                                    : state.history.undo(*current, components, ++state.editClock);
    if (!restored) {
        return;
    }
    const auto count = static_cast<std::uint32_t>(restored->getNodes().size());
    scene::commit(*state.world, std::move(*restored));
    if (state.selectedNode && *state.selectedNode >= count) {
        state.selectedNode = 0;
    }
    if (state.history.isAtSaved(id)) {
        state.markEditedSaved();  // back to the file: no longer unsaved
    } else {
        state.markEditedRestored();
    }
    state.status = done;
}

/// @brief Takes the material the Inspector shows back or forward.
void travelMaterial(EditorState& state, bool redo, const std::string& done) {
    const std::optional<core::asset::AssetId> shown = shownMaterial(state);
    auto materials = state.world->getResources().getMut<shader::MaterialAssets>();
    if (!shown || !materials) {
        return;
    }
    const core::asset::AssetId id = *shown;
    const shader::Material* current = materials->get(id);
    if (current == nullptr) {
        return;
    }
    std::optional<shader::Material> restored = redo
                                                   ? state.materialHistory.redo(id, *current, kCopy, ++state.editClock)
                                                   : state.materialHistory.undo(id, *current, kCopy, ++state.editClock);
    if (!restored) {
        return;
    }
    static_cast<void>(materials->define(state.inspectedMaterial, std::move(*restored)));
    state.materialUnsaved = !state.materialHistory.isAtSaved(id);
    state.status = done;
}

/// @brief Takes the particle effect the Particles panel shows back or forward.
void travelEffect(EditorState& state, bool redo, const std::string& done) {
    auto effects = state.world->getResources().getMut<particle::ParticleEffectAssets>();
    if (!state.selectedEffect || !effects) {
        return;
    }
    const core::asset::AssetId id = *state.selectedEffect;
    const particle::ParticleEffect* current = effects->get(id);
    if (current == nullptr) {
        return;
    }
    std::optional<particle::ParticleEffect> restored =
        redo ? state.effectHistory.redo(id, *current, kCopy, ++state.editClock)
             : state.effectHistory.undo(id, *current, kCopy, ++state.editClock);
    if (!restored) {
        return;
    }
    try {
        effects->replace(id, std::move(*restored));
    } catch (const std::exception& error) {
        state.refuse(error.what());
        return;
    }
    if (state.effectHistory.isAtSaved(id)) {
        std::erase(state.unsavedEffects, id);
    } else if (std::ranges::find(state.unsavedEffects, id) == state.unsavedEffects.end()) {
        state.unsavedEffects.push_back(id);
    }
    state.status = done;
}

/// @return The graph @p id as it is now; null: not read.
const animation::AnimGraph* graphOf(const animation::AnimGraphAssets& graphs, core::asset::AssetId id) {
    const animation::AnimGraphAssets::Entry* entry = graphs.get(id);
    return entry != nullptr ? entry->graph.get() : nullptr;
}

/// @brief Takes the animation graph the Animator panel shows back or forward.
void travelGraph(EditorState& state, bool redo, const std::string& done) {
    auto graphs = state.world->getResources().getMut<animation::AnimGraphAssets>();
    if (!state.selectedGraph || !graphs) {
        return;
    }
    const core::asset::AssetId id = *state.selectedGraph;
    const animation::AnimGraph* current = graphOf(*graphs, id);
    if (current == nullptr) {
        return;
    }
    std::optional<animation::AnimGraph> restored =
        redo ? state.graphHistory.redo(id, *current, kCopy, ++state.editClock)
             : state.graphHistory.undo(id, *current, kCopy, ++state.editClock);
    if (!restored) {
        return;
    }
    keepNodeSelected(state, *current, *restored);
    static_cast<void>(graphs->replace(id, std::move(*restored)));
    if (state.graphHistory.isAtSaved(id)) {
        std::erase(state.unsavedGraphs, id);
    } else if (std::ranges::find(state.unsavedGraphs, id) == state.unsavedGraphs.end()) {
        state.unsavedGraphs.push_back(id);
    }
    state.graphChangedAt = std::chrono::steady_clock::now();
    state.status = done;
}

/// @brief Undoes (or redoes, @p redo) the newest step of what is shown.
void travel(EditorState& state, bool redo) {
    const std::optional<Target> target = targetOf(state, redo);
    if (!target) {
        return;
    }
    const std::string done = doneText(redo, target->step);
    switch (target->document) {
        case Document::kCapsule:
            travelCapsule(state, redo, done);
            break;
        case Document::kMaterial:
            travelMaterial(state, redo, done);
            break;
        case Document::kEffect:
            travelEffect(state, redo, done);
            break;
        case Document::kGraph:
            travelGraph(state, redo, done);
            break;
    }
}

/// @brief Ends the step of the edited capsule, starting its history over if it was read again from its file.
void endCapsuleStep(EditorState& state) {
    const capsule::Capsule* current = editedCapsule(state);
    if (current == nullptr) {
        return;
    }
    const capsule::CapsuleId id = current->getId();
    if (state.history.endStep(*current, state.world->getComponents())) {
        state.markEditedSaved();  // read again from its file: what it holds now is the file
    } else if (!state.isEditedUnsaved()) {
        state.history.markSaved(id);
    }
}

/// @brief Ends the step of the material the Inspector shows.
void endMaterialStep(EditorState& state) {
    const std::optional<core::asset::AssetId> shown = shownMaterial(state);
    const auto* materials = state.world->getResources().get<shader::MaterialAssets>();
    if (!shown || materials == nullptr) {
        return;
    }
    const core::asset::AssetId id = *shown;
    const shader::Material* current = materials->get(id);
    if (current == nullptr) {
        return;
    }
    static_cast<void>(state.materialHistory.endStep(id, *current, 0, kCopy));
    if (!state.materialUnsaved) {
        state.materialHistory.markSaved(id);
    }
}

/// @brief Ends the step of the particle effect the Particles panel shows, starting over if it was read again.
void endEffectStep(EditorState& state) {
    const auto* effects = state.world->getResources().get<particle::ParticleEffectAssets>();
    if (!state.selectedEffect || effects == nullptr) {
        return;
    }
    const core::asset::AssetId id = *state.selectedEffect;
    const particle::ParticleEffect* current = effects->get(id);
    if (current == nullptr) {
        return;
    }
    if (state.effectHistory.endStep(id, *current, effects->getVersion(id), kCopy)) {
        std::erase(state.unsavedEffects, id);
    } else if (std::ranges::find(state.unsavedEffects, id) == state.unsavedEffects.end()) {
        state.effectHistory.markSaved(id);
    }
}

/// @brief Ends the step of the animation graph the Animator panel shows, starting over if it was read again.
void endGraphStep(EditorState& state) {
    const auto* graphs = state.world->getResources().get<animation::AnimGraphAssets>();
    if (!state.selectedGraph || graphs == nullptr) {
        return;
    }
    const core::asset::AssetId id = *state.selectedGraph;
    const animation::AnimGraphAssets::Entry* entry = graphs->get(id);
    if (entry == nullptr || entry->graph == nullptr) {
        return;
    }
    if (state.graphHistory.endStep(id, *entry->graph, entry->version, kCopy)) {
        std::erase(state.unsavedGraphs, id);
    } else if (std::ranges::find(state.unsavedGraphs, id) == state.unsavedGraphs.end()) {
        state.graphHistory.markSaved(id);
    }
}
}  // namespace

void undoEdit(EditorState& state) { travel(state, false); }

void redoEdit(EditorState& state) { travel(state, true); }

std::optional<std::string> nextEditText(const EditorState& state, bool redo) {
    const std::optional<Target> target = targetOf(state, redo);
    if (!target) {
        return std::nullopt;
    }
    const char* verb = redo ? "Redo" : "Undo";
    return target->step.label.empty() ? std::string{verb} : std::format("{} {}", verb, target->step.label);
}

void endEditStep(EditorState& state) {
    // A file saved here is read again by hot reload, with those that instance it: not the ones with changes to keep.
    if (auto files = state.world->getResources().getMut<capsule::CapsuleFiles>()) {
        files->setUnsaved(state.unsaved);
    }
    if (auto graphs = state.world->getResources().getMut<animation::AnimGraphAssets>()) {
        graphs->setUnsaved(state.unsavedGraphs);
    }
    if (ImGui::IsAnyItemActive() || state.sceneDrag) {
        return;
    }
    endCapsuleStep(state);
    endMaterialStep(state);
    endEffectStep(state);
    endGraphStep(state);
    autoSaveGraphs(state);
}

}  // namespace aylo::editor::panels
