/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** History
*/

#include "History.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "editor/scene/SceneEdit.hpp"
#include "plugins/capsule/Capsule.hpp"

namespace aylo::editor::scene {
namespace capsule = plugins::capsule;

History::History(const std::size_t limit) : _limit{std::max<std::size_t>(limit, 1)} {}

History::Track* History::find(const capsule::CapsuleId id) noexcept {
    const auto found = std::ranges::find(_tracks, id, &Track::id);
    return found != _tracks.end() ? &*found : nullptr;
}

const History::Track* History::find(const capsule::CapsuleId id) const noexcept {
    const auto found = std::ranges::find(_tracks, id, &Track::id);
    return found != _tracks.end() ? &*found : nullptr;
}

void History::changed(const capsule::CapsuleId id) {
    Track* track = find(id);
    if (track == nullptr || track->inStep || !track->base) {
        return;
    }
    track->undo.push_back(std::move(*track->base));
    track->base.reset();
    if (track->undo.size() > _limit) {
        track->undo.erase(track->undo.begin());
    }
    track->redo.clear();
    track->inStep = true;
}

void History::endStep(const capsule::Capsule& capsule, const ecs::Components& components) {
    Track* track = find(capsule.getId());
    if (track == nullptr) {
        track = &_tracks.emplace_back(Track{.id = capsule.getId()});
    }
    if (track->inStep || !track->base) {
        track->base = copyCapsule(capsule, components);
        track->inStep = false;
    }
}

bool History::isInStep(const capsule::CapsuleId id) const noexcept {
    const Track* track = find(id);
    return track != nullptr && track->inStep;
}

bool History::canUndo(const capsule::CapsuleId id) const noexcept {
    const Track* track = find(id);
    return track != nullptr && !track->undo.empty();
}

bool History::canRedo(const capsule::CapsuleId id) const noexcept {
    const Track* track = find(id);
    return track != nullptr && !track->redo.empty();
}

std::optional<capsule::Capsule> History::travel(Track& track, std::vector<capsule::Capsule>& from,
                                                std::vector<capsule::Capsule>& to, const capsule::Capsule& current,
                                                const ecs::Components& components) {
    if (from.empty()) {
        return std::nullopt;
    }
    capsule::Capsule target = std::move(from.back());
    from.pop_back();
    to.push_back(copyCapsule(current, components));
    track.base = copyCapsule(target, components);
    track.inStep = false;
    return target;
}

std::optional<capsule::Capsule> History::undo(const capsule::Capsule& current, const ecs::Components& components) {
    Track* track = find(current.getId());
    if (track == nullptr) {
        return std::nullopt;
    }
    return travel(*track, track->undo, track->redo, current, components);
}

std::optional<capsule::Capsule> History::redo(const capsule::Capsule& current, const ecs::Components& components) {
    Track* track = find(current.getId());
    if (track == nullptr) {
        return std::nullopt;
    }
    std::optional<capsule::Capsule> target = travel(*track, track->redo, track->undo, current, components);
    if (track->undo.size() > _limit) {
        track->undo.erase(track->undo.begin());
    }
    return target;
}

void History::forget(const capsule::CapsuleId id) {
    std::erase_if(_tracks, [id](const Track& track) { return track.id == id; });
}

}  // namespace aylo::editor::scene
