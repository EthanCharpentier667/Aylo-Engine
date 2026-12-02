/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** History
*/

#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "editor/Export.hpp"
#include "plugins/capsule/Capsule.hpp"

namespace aylo::ecs {
class Components;
}  // namespace aylo::ecs

namespace aylo::editor::scene {

/// @brief The undo and redo of the edits of capsules, one history per capsule. No ImGui here: the editor tells it what
/// changed and when a step ends.
/// @details A step is everything that changes between two calls of endStep(): a slider dragged for many frames, a
/// gizmo moved, a node renamed letter by letter is one step. The history keeps whole copies of the capsule
/// (copyCapsule()): the state before each step for undo, the state before each undo for redo.
/// @code
/// history.endStep(scene, components);   // each frame, once no widget is held: remembers the scene as it is
/// // ... an edit changes the scene ...
/// history.changed(scene.getId());       // the first change of a step keeps what endStep() remembered
/// if (auto before = history.undo(scene, components)) { commit(world, std::move(*before)); }
/// @endcode
class AYLO_EDITOR_API History {
  public:
    static constexpr std::size_t kDefaultLimit = 100;  ///< How many steps a capsule keeps to undo by default.

    /// @param limit How many steps each capsule keeps to undo; the oldest go first. At least 1.
    explicit History(std::size_t limit = kDefaultLimit);

    /// @brief Notes that the capsule @p id changed. The first change since the last endStep() starts a step: the state
    /// remembered by endStep() can be undone, and what was undone can no longer be redone.
    /// @details A capsule endStep() never saw has nothing to go back to: its change is not recorded.
    void changed(plugins::capsule::CapsuleId id);

    /// @brief Ends the step of @p capsule, if one is going on, and remembers @p capsule as it is now: the state the
    /// next step starts from. Does nothing while no step is going on and it has a state already.
    void endStep(const plugins::capsule::Capsule& capsule, const ecs::Components& components);

    /// @return Whether a step of the capsule @p id is going on: changed() was called and endStep() not yet.
    [[nodiscard]] bool isInStep(plugins::capsule::CapsuleId id) const noexcept;

    /// @return Whether the capsule @p id has a step to undo.
    [[nodiscard]] bool canUndo(plugins::capsule::CapsuleId id) const noexcept;

    /// @return Whether the capsule @p id has an undone step to redo.
    [[nodiscard]] bool canRedo(plugins::capsule::CapsuleId id) const noexcept;

    /// @brief Undoes the last step of @p current: @p current can be redone, and the history starts from what it gives.
    /// A step going on ends first.
    /// @return The capsule as it was before that step, to commit(); none: nothing to undo.
    [[nodiscard]] std::optional<plugins::capsule::Capsule> undo(const plugins::capsule::Capsule& current,
                                                                const ecs::Components& components);

    /// @brief Redoes the last undone step of @p current: @p current can be undone again.
    /// @return The capsule as it was after that step, to commit(); none: nothing to redo.
    [[nodiscard]] std::optional<plugins::capsule::Capsule> redo(const plugins::capsule::Capsule& current,
                                                                const ecs::Components& components);

    /// @brief Forgets everything about the capsule @p id: its file was read again, or deleted.
    void forget(plugins::capsule::CapsuleId id);

  private:
    /// @brief The history of one capsule.
    struct Track {
        plugins::capsule::CapsuleId id;                 ///< The capsule.
        std::optional<plugins::capsule::Capsule> base;  ///< The capsule when the last step ended; none: never seen.
        std::vector<plugins::capsule::Capsule> undo;    ///< The states before each step, the newest last.
        std::vector<plugins::capsule::Capsule> redo;    ///< The states before each undo, the newest last.
        bool inStep{false};                             ///< Whether a step is going on.
    };

    /// @return The history of @p id; null: it has none.
    [[nodiscard]] Track* find(plugins::capsule::CapsuleId id) noexcept;
    [[nodiscard]] const Track* find(plugins::capsule::CapsuleId id) const noexcept;

    /// @brief Moves @p from's newest state to the capsule to give back, and @p current to @p to.
    [[nodiscard]] static std::optional<plugins::capsule::Capsule> travel(Track& track,
                                                                         std::vector<plugins::capsule::Capsule>& from,
                                                                         std::vector<plugins::capsule::Capsule>& to,
                                                                         const plugins::capsule::Capsule& current,
                                                                         const ecs::Components& components);

    std::size_t _limit;          ///< How many steps each capsule keeps to undo.
    std::vector<Track> _tracks;  ///< One per capsule seen.
};

}  // namespace aylo::editor::scene
