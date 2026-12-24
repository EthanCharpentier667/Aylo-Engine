/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Interpolator
*/

#include "aylo/replication/client/Interpolator.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/type/TypeInfo.hpp"

namespace aylo::replication::client {
namespace {
constexpr double kMaxCorrection = 0.1;  ///< The display clock runs at most 10 % faster or slower to catch up.
constexpr double kSnapFactor = 2.0;     ///< Set right when it drifts more than this many delays.

/// @brief Blends @p count values of type @p Value at @p offset from @p from towards @p to, into @p out.
template <typename Value>
void blend(std::span<std::byte> out, std::span<const std::byte> from, std::span<const std::byte> to,
           const std::size_t offset, const std::size_t count, const double amount) {
    for (std::size_t index = 0; index < count; ++index) {
        const std::size_t at = offset + (index * sizeof(Value));
        if (at + sizeof(Value) > out.size() || at + sizeof(Value) > to.size()) {
            return;
        }
        Value start{};
        Value end{};
        std::memcpy(&start, from.subspan(at, sizeof(Value)).data(), sizeof(Value));
        std::memcpy(&end, to.subspan(at, sizeof(Value)).data(), sizeof(Value));
        const auto value = static_cast<Value>(start + ((end - start) * amount));
        std::memcpy(out.subspan(at, sizeof(Value)).data(), &value, sizeof(Value));
    }
}

/// @return How many floats one value of a field type holds; 0 for a type that is not blended.
[[nodiscard]] std::size_t floatsOf(const ecs::FieldType type) noexcept {
    switch (type) {
        case ecs::FieldType::kF32:
            return 1;
        case ecs::FieldType::kVec2:
            return 2;
        case ecs::FieldType::kVec3:
            return 3;
        case ecs::FieldType::kVec4:
            return 4;
        default:
            return 0;
    }
}
}  // namespace

void Interpolator::setRates(const std::uint32_t tickRate, const std::uint32_t snapshotRate) noexcept {
    if (tickRate == 0 || snapshotRate == 0) {
        return;
    }
    _tickRate = static_cast<double>(tickRate);
    _interval = _tickRate / static_cast<double>(snapshotRate);
    updateDelay();
}

void Interpolator::noteArrival(const std::uint32_t tick, const double seconds) {
    _arrivals.push_back({.tick = tick, .seconds = seconds});
    while (_arrivals.size() > kJitterWindow) {
        _arrivals.pop_front();
    }
    updateDelay();
}

void Interpolator::updateDelay() noexcept {
    const double base = 2.0 * _interval;
    double jitter = 0.0;
    if (!_arrivals.empty()) {
        // Each arrival's time minus its tick's time: equal if every snapshot came as fast, the spread is the jitter.
        // Computed here, from the rate known now: the first arrivals can come before the rates.
        double earliest = std::numeric_limits<double>::max();
        double latest = std::numeric_limits<double>::lowest();
        for (const Arrival& arrival : _arrivals) {
            const double offset = arrival.seconds - (static_cast<double>(arrival.tick) / _tickRate);
            earliest = std::min(earliest, offset);
            latest = std::max(latest, offset);
        }
        jitter = (latest - earliest) * _tickRate;
    }
    _delay = std::min(base + jitter, std::max(base, kMaxDelaySeconds * _tickRate));
}

double Interpolator::delayTicks() const noexcept { return _delay; }

void Interpolator::noteSnapshot(const std::uint32_t tick) noexcept { _newest = std::max(_newest, tick); }

void Interpolator::record(const std::uint64_t key, const std::uint32_t tick, const std::span<const std::byte> value,
                          const std::uint32_t heldSince) {
    std::vector<Sample>& samples = _tracks[key];
    if (!samples.empty() && tick == samples.back().tick) {
        samples.back().value.assign(value.begin(), value.end());
        return;
    }
    if (!samples.empty() && tick < samples.back().tick) {
        return;  // an older snapshot
    }
    if (!samples.empty() && samples.back().tick < heldSince && heldSince < tick) {
        Sample held{.tick = heldSince, .value = samples.back().value};
        samples.push_back(std::move(held));
    }
    samples.push_back({.tick = tick, .value = {value.begin(), value.end()}});
    if (samples.size() > kMaxSamples) {
        samples.erase(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(samples.size() - kMaxSamples));
    }
}

void Interpolator::forget(const std::uint64_t key) { _tracks.erase(key); }

void Interpolator::advance(const double seconds) noexcept {
    if (_newest == 0) {
        return;
    }
    const double target = static_cast<double>(_newest) - _delay;
    if (!_display) {
        _display = target;
        return;
    }
    const double step = std::max(seconds, 0.0) * _tickRate;
    double display = *_display + step;
    const double drift = target - display;
    if (std::abs(drift) > kSnapFactor * _delay) {
        display = target;  // far off (a pause, a long loss): no point in catching up slowly
    } else {
        display += std::clamp(drift, -kMaxCorrection * step, kMaxCorrection * step);
    }
    _display = display;
}

std::optional<double> Interpolator::displayTick() const noexcept { return _display; }

std::optional<std::vector<std::byte>> Interpolator::sample(const std::uint64_t key, const ecs::TypeInfo& type) const {
    const auto found = _tracks.find(key);
    if (!_display || found == _tracks.end() || found->second.empty()) {
        return std::nullopt;
    }
    const std::vector<Sample>& samples = found->second;
    const double display = *_display;
    // The first value after the display tick; the one before it is where the blend starts.
    const auto after = std::ranges::find_if(samples, [display](const Sample& value) { return value.tick > display; });
    if (after == samples.begin()) {
        return after->value;  // the display has not reached the first value: show it as it is
    }
    const Sample& from = *std::prev(after);
    if (after == samples.end()) {
        return from.value;  // nothing newer: hold the last value, never guess ahead
    }
    const double amount = (display - from.tick) / static_cast<double>(after->tick - from.tick);
    std::vector<std::byte> out = from.value;
    for (const ecs::FieldInfo& field : type.fields) {
        if (field.list != nullptr) {
            continue;
        }
        if (const std::size_t floats = floatsOf(field.type); floats != 0) {
            blend<float>(out, from.value, after->value, field.offset, floats * field.count, amount);
        } else if (field.type == ecs::FieldType::kF64) {
            blend<double>(out, from.value, after->value, field.offset, field.count, amount);
        }
    }
    return out;
}

std::vector<std::uint64_t> Interpolator::keys() const {
    std::vector<std::uint64_t> keys;
    keys.reserve(_tracks.size());
    for (const auto& [key, samples] : _tracks) {
        keys.push_back(key);
    }
    return keys;
}

void Interpolator::prune() {
    if (!_display) {
        return;
    }
    const double display = *_display;
    for (auto& [key, samples] : _tracks) {
        const auto after =
            std::ranges::find_if(samples, [display](const Sample& value) { return value.tick > display; });
        if (after != samples.begin()) {
            samples.erase(samples.begin(), std::prev(after));  // keep the one the blend starts from
        }
    }
}

}  // namespace aylo::replication::client
