/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** System
*/

#include "System.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "aylo/ecs/change/Tick.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/system/SystemAccess.hpp"
#include "aylo/ecs/system/SystemParam.hpp"
#include "aylo/ecs/world/World.hpp"

namespace aylo::ecs {
std::string_view System::getName() const noexcept { return _name; }

Side System::getSide() const noexcept { return _side; }

const SystemAccess& System::getAccess() const noexcept { return _access; }

const SystemAccess& System::getDeclaredAccess() const noexcept { return _declaredAccess; }

bool System::takeAccessGrowth() noexcept {
    const std::uint64_t version = _access.getVersion();
    if (version == _seenVersion) {
        return false;
    }
    _seenVersion = version;
    return true;
}

Tick System::getLastRun() const noexcept { return _lastRun; }

void System::setSide(Side side) noexcept { _side = side; }

bool System::runsWhilePaused() const noexcept { return _whilePaused; }

void System::setRunsWhilePaused(bool runs) noexcept { _whilePaused = runs; }

bool System::isPredicted() const noexcept { return _predicted; }

void System::setPredicted(const bool predicted) noexcept { _predicted = predicted; }

const std::string& System::getGroup() const noexcept { return _group; }

void System::setGroup(std::string group) { _group = std::move(group); }

void System::setRunCondition(RunCondition condition) { _condition = std::move(condition); }

bool System::hasRunCondition() const noexcept { return static_cast<bool>(_condition); }

bool System::canRun() const { return !_condition || _condition(*_world); }

void System::run() {
    const Tick thisRun = _world->getChangeTick();
    _body->run(SystemContext{.world = _world,
                             .commands = &_commands,
                             .lastRun = _lastRun,
                             .thisRun = thisRun,
                             .access = &_access,
                             .side = _side});
    _lastRun = thisRun;
    _world->advanceChangeTick();  // the next run starts after this tick: what this run wrote is not reported to it
}

void System::flushCommands() { _commands.flush(); }
}  // namespace aylo::ecs
