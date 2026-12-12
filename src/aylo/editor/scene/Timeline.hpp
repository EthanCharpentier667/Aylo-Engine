/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Timeline
*/

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aylo::editor::scene {

/// @brief What the next undo or redo of a document would do, for the Edit menu and to choose between documents.
struct StepInfo {
    std::string_view label;  ///< What the step did ("Move 'ship'"); "" when the edit gave none.
    std::uint64_t stamp{0};  ///< When it was pushed, from the editor's clock: the newest is undone first.
};

/// @brief The undo and redo of one document (a capsule, a material, a particle effect). No ImGui here: the editor
/// tells it what changed and when a step ends.
/// @details A step is everything that changes between two calls of endStep(): a slider dragged for many frames, a
/// gizmo moved, a name typed letter by letter is one step. It keeps whole copies of the document, made by the `copy`
/// the calls take (`Value(const Value&)`): the state before each step for undo, the state before each undo for redo.
/// Each state has a version, so isAtSaved() knows whether undoing went back to the saved one.
template <typename Value>
class Timeline {
  public:
    /// @param limit How many steps it keeps to undo; the oldest go first. At least 1.
    explicit Timeline(std::size_t limit) : _limit{std::max<std::size_t>(limit, 1)} {}

    /// @brief Notes a change. The first one since the last endStep() starts a step named @p label: the state
    /// endStep() remembered can be undone, and what was undone can no longer be redone. Later changes of the same
    /// step keep its label. Nothing is recorded before endStep() saw the document once.
    void changed(std::string_view label, std::uint64_t stamp) {
        if (_inStep || !_base) {
            return;
        }
        _undo.push_back(Step{.state = std::move(*_base), .label = std::string{label}, .version = _now, .stamp = stamp});
        _base.reset();
        if (_undo.size() > _limit) {
            _undo.erase(_undo.begin());
        }
        _redo.clear();
        _inStep = true;
        _now = ++_versions;
    }

    /// @brief Ends the step going on, if any, and remembers @p now as the state the next one starts from.
    /// @param revision How many times the document was replaced where it lives (Capsule::getVersion()): when it
    /// changed with no changed() nor undo since the last call, the document was read again from its file, and the
    /// history starts over from it, saved.
    /// @return Whether it started over.
    template <typename Copy>
    bool endStep(const Value& now, std::uint64_t revision, const Copy& copy) {
        if (_base && !_inStep && !_travelled && revision != _revision) {
            _undo.clear();
            _redo.clear();
            _base = copy(now);
            _now = ++_versions;
            _saved = _now;
            _revision = revision;
            return true;
        }
        if (_inStep || !_base) {
            _base = copy(now);
            _inStep = false;
        }
        _revision = revision;
        _travelled = false;
        return false;
    }

    /// @brief Undoes the last step of @p current: @p current can be redone. A step going on ends first.
    /// @return The document as it was before that step, to put back; none: nothing to undo.
    template <typename Copy>
    std::optional<Value> undo(const Value& current, const Copy& copy, std::uint64_t stamp) {
        return travel(_undo, _redo, current, copy, stamp);
    }

    /// @brief Redoes the last undone step of @p current: @p current can be undone again.
    /// @return The document as it was after that step, to put back; none: nothing to redo.
    template <typename Copy>
    std::optional<Value> redo(const Value& current, const Copy& copy, std::uint64_t stamp) {
        std::optional<Value> target = travel(_redo, _undo, current, copy, stamp);
        if (_undo.size() > _limit) {
            _undo.erase(_undo.begin());
        }
        return target;
    }

    /// @return Whether a step is going on: changed() was called and endStep() not yet.
    [[nodiscard]] bool isInStep() const noexcept { return _inStep; }

    /// @return What the next undo does; none: nothing to undo.
    [[nodiscard]] std::optional<StepInfo> nextUndo() const noexcept { return infoOf(_undo); }

    /// @return What the next redo does; none: nothing to redo.
    [[nodiscard]] std::optional<StepInfo> nextRedo() const noexcept { return infoOf(_redo); }

    /// @brief Notes that the document as it is now is the one in its file.
    void markSaved() noexcept { _saved = _now; }

    /// @return Whether the document is the one markSaved() last noted: no step going on, and undo or redo came back
    /// to it.
    [[nodiscard]] bool isAtSaved() const noexcept { return !_inStep && _saved == _now; }

  private:
    /// @brief A state of the document and the step it leads to.
    struct Step {
        Value state;               ///< The document.
        std::string label;         ///< The step between this state and the next.
        std::uint64_t version{0};  ///< The state's version.
        std::uint64_t stamp{0};    ///< When it was pushed.
    };

    [[nodiscard]] static std::optional<StepInfo> infoOf(const std::vector<Step>& steps) noexcept {
        if (steps.empty()) {
            return std::nullopt;
        }
        return StepInfo{.label = steps.back().label, .stamp = steps.back().stamp};
    }

    /// @brief Moves @p from's newest state to the document to give back, and @p current to @p to.
    template <typename Copy>
    std::optional<Value> travel(std::vector<Step>& from, std::vector<Step>& to, const Value& current, const Copy& copy,
                                std::uint64_t stamp) {
        if (from.empty()) {
            return std::nullopt;
        }
        Step target = std::move(from.back());
        from.pop_back();
        to.push_back(Step{.state = copy(current), .label = std::move(target.label), .version = _now, .stamp = stamp});
        _now = target.version;
        _base = copy(target.state);
        _inStep = false;
        _travelled = true;  // putting it back replaces it where it lives: not a read of its file
        return std::move(target.state);
    }

    std::size_t _limit;                   ///< How many steps it keeps to undo.
    std::optional<Value> _base;           ///< The document when the last step ended; none: never seen, or in a step.
    std::vector<Step> _undo;              ///< The states before each step, the newest last.
    std::vector<Step> _redo;              ///< The states before each undo, the newest last.
    bool _inStep{false};                  ///< Whether a step is going on.
    bool _travelled{false};               ///< Whether an undo or redo happened since the last endStep().
    std::uint64_t _revision{0};           ///< The document's revision at the last endStep().
    std::uint64_t _versions{0};           ///< The last version given.
    std::uint64_t _now{0};                ///< The version of the document as it is.
    std::optional<std::uint64_t> _saved;  ///< The version in its file; none: unknown.
};

/// @brief One Timeline per document, found by @p Key (a CapsuleId, an AssetId).
template <typename Key, typename Value>
class KeyedHistory {
  public:
    static constexpr std::size_t kDefaultLimit = 100;  ///< How many steps a document keeps to undo by default.

    /// @param limit How many steps each document keeps to undo.
    explicit KeyedHistory(std::size_t limit = kDefaultLimit) : _limit{limit} {}

    /// @brief Timeline::changed() of @p key; nothing for a document endStep() never saw.
    void changed(const Key& key, std::string_view label = {}, std::uint64_t stamp = 0) {
        if (Timeline<Value>* timeline = find(key)) {
            timeline->changed(label, stamp);
        }
    }

    /// @brief Timeline::endStep() of @p key, starting its timeline the first time.
    template <typename Copy>
    bool endStep(const Key& key, const Value& now, std::uint64_t revision, const Copy& copy) {
        Timeline<Value>* timeline = find(key);
        if (timeline == nullptr) {
            timeline = &_timelines.emplace_back(key, Timeline<Value>{_limit}).second;
        }
        return timeline->endStep(now, revision, copy);
    }

    /// @brief Timeline::undo() of @p key.
    template <typename Copy>
    std::optional<Value> undo(const Key& key, const Value& current, const Copy& copy, std::uint64_t stamp = 0) {
        Timeline<Value>* timeline = find(key);
        return timeline != nullptr ? timeline->undo(current, copy, stamp) : std::nullopt;
    }

    /// @brief Timeline::redo() of @p key.
    template <typename Copy>
    std::optional<Value> redo(const Key& key, const Value& current, const Copy& copy, std::uint64_t stamp = 0) {
        Timeline<Value>* timeline = find(key);
        return timeline != nullptr ? timeline->redo(current, copy, stamp) : std::nullopt;
    }

    /// @return Whether a step of @p key is going on.
    [[nodiscard]] bool isInStep(const Key& key) const noexcept {
        const Timeline<Value>* timeline = find(key);
        return timeline != nullptr && timeline->isInStep();
    }

    /// @return What the next undo of @p key does; none: nothing to undo.
    [[nodiscard]] std::optional<StepInfo> nextUndo(const Key& key) const noexcept {
        const Timeline<Value>* timeline = find(key);
        return timeline != nullptr ? timeline->nextUndo() : std::nullopt;
    }

    /// @return What the next redo of @p key does; none: nothing to redo.
    [[nodiscard]] std::optional<StepInfo> nextRedo(const Key& key) const noexcept {
        const Timeline<Value>* timeline = find(key);
        return timeline != nullptr ? timeline->nextRedo() : std::nullopt;
    }

    /// @return Whether @p key has a step to undo.
    [[nodiscard]] bool canUndo(const Key& key) const noexcept { return nextUndo(key).has_value(); }

    /// @return Whether @p key has an undone step to redo.
    [[nodiscard]] bool canRedo(const Key& key) const noexcept { return nextRedo(key).has_value(); }

    /// @brief Timeline::markSaved() of @p key, if it has a timeline.
    void markSaved(const Key& key) noexcept {
        if (Timeline<Value>* timeline = find(key)) {
            timeline->markSaved();
        }
    }

    /// @return Timeline::isAtSaved() of @p key; false for a document never seen.
    [[nodiscard]] bool isAtSaved(const Key& key) const noexcept {
        const Timeline<Value>* timeline = find(key);
        return timeline != nullptr && timeline->isAtSaved();
    }

    /// @brief Forgets everything about @p key: its file was deleted, or it is gone.
    void forget(const Key& key) {
        std::erase_if(_timelines, [&key](const auto& entry) { return entry.first == key; });
    }

  private:
    [[nodiscard]] Timeline<Value>* find(const Key& key) noexcept {
        const auto found = std::ranges::find(_timelines, key, [](const auto& entry) { return entry.first; });
        return found != _timelines.end() ? &found->second : nullptr;
    }
    [[nodiscard]] const Timeline<Value>* find(const Key& key) const noexcept {
        const auto found = std::ranges::find(_timelines, key, [](const auto& entry) { return entry.first; });
        return found != _timelines.end() ? &found->second : nullptr;
    }

    std::size_t _limit;                                       ///< How many steps each document keeps.
    std::vector<std::pair<Key, Timeline<Value>>> _timelines;  ///< One per document seen.
};

}  // namespace aylo::editor::scene
