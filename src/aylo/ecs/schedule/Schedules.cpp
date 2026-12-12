/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Schedules
*/

#include "Schedules.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aylo/ecs/event/EventInfo.hpp"
#include "aylo/ecs/event/Events.hpp"
#include "aylo/ecs/exceptions/ScheduleException.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/FrameClock.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/schedule/Schedule.hpp"
#include "aylo/ecs/state/States.hpp"
#include "aylo/ecs/system/System.hpp"
#include "aylo/ecs/world/World.hpp"

namespace aylo::ecs {
namespace {
/// @return One schedule per phase, in phase order.
template <std::size_t... Indices>
[[nodiscard]] std::array<Schedule, kPhaseCount> makeSchedules(World& world, RunMode mode,
                                                              std::index_sequence<Indices...> /*indices*/) {
    return {Schedule{world, mode, static_cast<Phase>(Indices)}...};
}
}  // namespace

Schedules::Schedules(World& world, RunMode mode)
    : _world{&world}, _mode{mode}, _schedules{makeSchedules(world, mode, std::make_index_sequence<kPhaseCount>{})} {}

RunMode Schedules::getRunMode() const noexcept { return _mode; }

const Schedule& Schedules::getSchedule(Phase phase) const noexcept {
    return *std::next(_schedules.begin(), static_cast<std::ptrdiff_t>(phase));
}

std::vector<std::string_view> Schedules::getOrder(Phase phase) const { return getSchedule(phase).getOrder(); }

FrameClock* Schedules::getClock() const noexcept { return _clock.get(); }

void Schedules::setClock(std::unique_ptr<FrameClock> clock) noexcept { _clock = std::move(clock); }

Schedule::SystemConfig Schedules::addSystem(Phase phase, System system) {
    const Schedule& target = getSchedule(phase);  // its own duplicates: reported by Schedule::addSystem()
    for (const Schedule& schedule : _schedules) {
        if (&schedule != &target && schedule.contains(system.getName())) {
            throw exceptions::ScheduleException{
                std::format("Two systems are named '{}' (phases {} and {}): names must be unique", system.getName(),
                            toString(schedule.getPhase()), toString(phase))};
        }
    }
    if (!system.getGroup().empty()) {
        declareGroup(system.getGroup());
    }
    declareElsewhere(phase, std::string{system.getName()});
    return at(phase).addSystem(std::move(system));
}

void Schedules::replaceSystems(Phase phase, std::vector<Schedule::SystemSpec> systems,
                               std::span<const std::string> removed) {
    const Schedule& target = getSchedule(phase);
    for (const Schedule& schedule : _schedules) {
        for (const Schedule::SystemSpec& spec : systems) {
            if (&schedule != &target && schedule.contains(spec.system.getName())) {
                throw exceptions::ScheduleException{
                    std::format("Two systems are named '{}' (phases {} and {}): names must be unique",
                                spec.system.getName(), toString(schedule.getPhase()), toString(phase))};
            }
        }
    }
    for (const Schedule::SystemSpec& spec : systems) {
        if (!spec.system.getGroup().empty()) {
            declareGroup(spec.system.getGroup());
        }
        declareElsewhere(phase, std::string{spec.system.getName()});
    }
    at(phase).replaceSystems(std::move(systems), removed);
}

void Schedules::declareElsewhere(Phase phase, const std::string& name) {
    for (Schedule& schedule : _schedules) {
        if (schedule.getPhase() != phase) {
            schedule.declareElsewhere(name);
        }
    }
}

void Schedules::declareGroup(const std::string& group) {
    for (Schedule& schedule : _schedules) {
        schedule.declareGroup(group);
    }
}

void Schedules::build() {
    for (Schedule& schedule : _schedules) {
        schedule.build();
    }
}

void Schedules::run(Phase phase, bool simulates) { at(phase).run(simulates); }

bool Schedules::hasPredicted() const noexcept {
    return std::next(_schedules.begin(), static_cast<std::ptrdiff_t>(Phase::kFixedUpdate))->hasPredicted();
}

void Schedules::runPredicted() { at(Phase::kFixedUpdate).runPredicted(); }

bool Schedules::isPaused() const noexcept { return _paused; }

void Schedules::setPaused(bool paused) noexcept {
    _paused = paused;
    _stepRequested = false;
}

void Schedules::step() noexcept { _stepRequested = _paused; }

void Schedules::runFrame() {
    buildChanged();
    const std::uint32_t measured = _clock ? _clock->startFrame(*_world) : 0;
    // A paused frame drops the ticks the clock counted, so resuming does not catch up on the time spent paused.
    const bool simulates = !_paused || std::exchange(_stepRequested, false);
    std::uint32_t ticks = 0;
    if (simulates && !_paused) {
        ticks = measured;
    } else if (simulates && _clock) {
        ticks = 1;  // a step simulates one tick
    }
    if (!_started) {
        run(Phase::kStartup);
        _started = true;
    }
    run(Phase::kPreUpdate, simulates);
    if (simulates) {
        runStateTransitions();  // after the inputs and the network of the frame, before the gameplay
    }
    for (std::uint32_t done = 0; done < ticks; ++done) {
        run(Phase::kFixedUpdate);
        updateFixedEvents();
        if (_clock) {
            _clock->finishFixedTick(*_world);
        }
    }
    if (simulates) {
        if (_clock) {
            _clock->startUpdate(*_world);
        }
        run(Phase::kUpdate);
    }
    run(Phase::kPostUpdate, simulates);
    run(Phase::kRender, simulates);
    updateFrameEvents();
}

void Schedules::runStateTransitions() {
    Resources& resources = _world->getResources();
    const auto* states = resources.get<States>();
    if (states == nullptr || !states->hasPending()) {
        return;
    }
    // Fetched again at each step: a system of the transition may insert resources and move the storage.
    resources.getMut<States>()->beginExit();
    run(Phase::kStateTransition);
    resources.getMut<States>()->beginEnter();
    run(Phase::kStateTransition);
    resources.getMut<States>()->finish();
}

Schedule& Schedules::at(Phase phase) noexcept {
    return *std::next(_schedules.begin(), static_cast<std::ptrdiff_t>(phase));
}

void Schedules::buildChanged() {
    for (Schedule& schedule : _schedules) {
        if (!schedule.isBuilt()) {
            schedule.build();
        }
    }
}

void Schedules::updateFixedEvents() noexcept {
    for (const EventId id : getSchedule(Phase::kFixedUpdate).getWrittenEvents()) {
        static_cast<void>(_world->getEvents().update(id));
    }
}

void Schedules::updateFrameEvents() noexcept {
    Events& events = _world->getEvents();
    const std::span<const EventId> fixed = getSchedule(Phase::kFixedUpdate).getWrittenEvents();
    const std::size_t count = events.getRegistry().getCount();  // ids are 0 to count - 1
    for (std::size_t index = 0; index < count; ++index) {
        const auto id = static_cast<EventId>(index);
        if (!std::ranges::binary_search(fixed, id)) {
            static_cast<void>(events.update(id));
        }
    }
}
}  // namespace aylo::ecs
