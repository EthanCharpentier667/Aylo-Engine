/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditHistory
*/

#include <imgui.h>

#include <cstdint>
#include <optional>
#include <utility>

#include "aylo/ecs/world/World.hpp"
#include "editor/EditorState.hpp"
#include "editor/panels/Panels.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"

namespace aylo::editor::panels {
namespace {
namespace capsule = plugins::capsule;

/// @return The capsule being edited, while editing; null: none, or playing.
const capsule::Capsule* editedCapsule(const EditorState& state) {
    const auto edited = state.getEdited();
    const auto* capsules = state.world->getResources().get<capsule::Capsules>();
    if (state.play.isPlaying() || !edited || capsules == nullptr) {
        return nullptr;
    }
    return capsules->find(*edited);
}

/// @brief Puts back the capsule @p restored gave, if any, and keeps the selection on a node it still has.
void restore(EditorState& state, std::optional<capsule::Capsule> restored, const char* done) {
    if (!restored) {
        return;
    }
    const auto count = static_cast<std::uint32_t>(restored->getNodes().size());
    scene::commit(*state.world, std::move(*restored));
    if (state.selectedNode && *state.selectedNode >= count) {
        state.selectedNode = 0;
    }
    state.markEditedRestored();
    state.status = done;
}
}  // namespace

void undoEdit(EditorState& state) {
    if (const capsule::Capsule* current = editedCapsule(state)) {
        restore(state, state.history.undo(*current, state.world->getComponents()), "Undone");
    }
}

void redoEdit(EditorState& state) {
    if (const capsule::Capsule* current = editedCapsule(state)) {
        restore(state, state.history.redo(*current, state.world->getComponents()), "Redone");
    }
}

void endEditStep(EditorState& state) {
    if (ImGui::IsAnyItemActive() || state.sceneDrag) {
        return;
    }
    if (const capsule::Capsule* current = editedCapsule(state)) {
        state.history.endStep(*current, state.world->getComponents());
    }
}

}  // namespace aylo::editor::panels
