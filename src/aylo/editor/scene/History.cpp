/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** History
*/

#include "History.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "editor/scene/SceneEdit.hpp"
#include "editor/scene/Timeline.hpp"
#include "plugins/capsule/Capsule.hpp"

namespace aylo::editor::scene {
namespace capsule = plugins::capsule;

namespace {
/// @brief Copies a capsule with the components that know its values.
struct CapsuleCopy {
    const ecs::Components* components;
    capsule::Capsule operator()(const capsule::Capsule& from) const { return copyCapsule(from, *components); }
};
}  // namespace

History::History(const std::size_t limit) : _capsules{std::max<std::size_t>(limit, 1)} {}

void History::changed(const capsule::CapsuleId id, const std::string_view label, const std::uint64_t stamp) {
    _capsules.changed(id, label, stamp);
}

bool History::endStep(const capsule::Capsule& capsule, const ecs::Components& components) {
    return _capsules.endStep(capsule.getId(), capsule, capsule.getVersion(), CapsuleCopy{&components});
}

bool History::isInStep(const capsule::CapsuleId id) const noexcept { return _capsules.isInStep(id); }

bool History::canUndo(const capsule::CapsuleId id) const noexcept { return _capsules.canUndo(id); }

bool History::canRedo(const capsule::CapsuleId id) const noexcept { return _capsules.canRedo(id); }

std::optional<StepInfo> History::nextUndo(const capsule::CapsuleId id) const noexcept { return _capsules.nextUndo(id); }

std::optional<StepInfo> History::nextRedo(const capsule::CapsuleId id) const noexcept { return _capsules.nextRedo(id); }

std::optional<capsule::Capsule> History::undo(const capsule::Capsule& current, const ecs::Components& components,
                                              const std::uint64_t stamp) {
    return _capsules.undo(current.getId(), current, CapsuleCopy{&components}, stamp);
}

std::optional<capsule::Capsule> History::redo(const capsule::Capsule& current, const ecs::Components& components,
                                              const std::uint64_t stamp) {
    return _capsules.redo(current.getId(), current, CapsuleCopy{&components}, stamp);
}

void History::markSaved(const capsule::CapsuleId id) noexcept { _capsules.markSaved(id); }

bool History::isAtSaved(const capsule::CapsuleId id) const noexcept { return _capsules.isAtSaved(id); }

void History::forget(const capsule::CapsuleId id) { _capsules.forget(id); }

}  // namespace aylo::editor::scene
