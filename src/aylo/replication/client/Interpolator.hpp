/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Interpolator
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include "aylo/ecs/type/TypeInfo.hpp"
#include "aylo/replication/Export.hpp"

namespace aylo::replication::client {

/// @brief Shows the values of interpolated components a little in the past, blended between the two snapshots around
/// that moment, so that what the server moves glides instead of jumping from one snapshot to the next (NET-22).
///
/// @details It keeps, per component of a replicated entity (a key the caller chooses), the values the snapshots gave
/// and their server ticks. A display clock runs `delay` ticks behind the newest snapshot: advanced by the frame time,
/// gently corrected (at most 10 % faster or slower) when it drifts, set right when it is far off. The ticks, not the
/// arrival times, space the values, so jitter in the network does not make the motion speed up and slow down. The
/// delay is two snapshot intervals plus the jitter measured on the recent arrivals (noteArrival()), at most
/// kMaxDelaySeconds: short on a steady connection, longer only when the snapshots really arrive unevenly. Numbers
/// and vectors (`f32`, `f64`, `vec2`, `vec3`, `vec4`) are blended; every other field takes the value of the older
/// snapshot. It knows no world and no network: the client state feeds it.
class AYLO_REPLICATION_API Interpolator {
  public:
    static constexpr std::size_t kMaxSamples = 64;     ///< The most values kept per component; the oldest go first.
    static constexpr std::size_t kJitterWindow = 120;  ///< How many recent arrivals the jitter is measured on.
    static constexpr double kMaxDelaySeconds = 0.25;   ///< The jitter never makes the delay longer than this.

    /// @brief Sets the server's rates, from which the delay comes: two snapshot intervals, plus the jitter.
    /// @param tickRate The server's ticks per second, above 0.
    /// @param snapshotRate The server's snapshots per second, above 0.
    void setRates(std::uint32_t tickRate, std::uint32_t snapshotRate) noexcept;

    /// @return How far behind the newest snapshot the display runs, in ticks.
    [[nodiscard]] double delayTicks() const noexcept;

    /// @brief Notes that the snapshot of @p tick was applied: the display clock follows the newest.
    void noteSnapshot(std::uint32_t tick) noexcept;

    /// @brief Notes when the snapshot of @p tick arrived, to measure the jitter: how much later than the earliest
    /// the snapshots of the last kJitterWindow arrivals came, given their ticks. The delay grows by that much.
    /// @param tick The server tick of the snapshot.
    /// @param seconds When it arrived, on any clock that only goes forward.
    void noteArrival(std::uint32_t tick, double seconds);

    /// @brief Records the value a component has at @p tick, in place of the one recorded for that tick, if any.
    /// @param key The component of an entity.
    /// @param tick The server tick of the snapshot that gave it.
    /// @param value The component's bytes: plain data.
    /// @param heldSince The last snapshot applied whole before this one: a component no snapshot changed until then
    /// still had its last value there, so that value is recorded at that tick first. 0: none.
    void record(std::uint64_t key, std::uint32_t tick, std::span<const std::byte> value, std::uint32_t heldSince);

    /// @brief Forgets the values of a component: it was removed, or its entity despawned.
    void forget(std::uint64_t key);

    /// @brief Forgets every component whose key @p matches says so.
    template <typename Predicate>
    void forgetIf(Predicate matches) {
        std::erase_if(_tracks, [&](const auto& entry) { return matches(entry.first); });
    }

    /// @brief Advances the display clock by a frame.
    /// @param seconds The frame's duration.
    void advance(double seconds) noexcept;

    /// @return The server tick the display shows, fractional; none before the first snapshot.
    [[nodiscard]] std::optional<double> displayTick() const noexcept;

    /// @return The value of the component at the display tick, blended field by field as @p type says; none if the
    /// component has no value, or the clock has not started.
    [[nodiscard]] std::optional<std::vector<std::byte>> sample(std::uint64_t key, const ecs::TypeInfo& type) const;

    /// @return The keys of every component with values.
    [[nodiscard]] std::vector<std::uint64_t> keys() const;

    /// @brief Drops the values the display has gone past, keeping the one it blends from.
    void prune();

  private:
    /// @brief A value of a component and the tick it had it.
    struct Sample {
        std::uint32_t tick{0};
        std::vector<std::byte> value;
    };

    /// @brief Sets the delay from the snapshot interval and the jitter of the recent arrivals.
    void updateDelay() noexcept;

    std::unordered_map<std::uint64_t, std::vector<Sample>> _tracks;  ///< The values of each component, oldest first.
    /// @brief A snapshot's arrival: its tick, and when it came.
    struct Arrival {
        std::uint32_t tick{0};
        double seconds{0.0};
    };

    std::deque<Arrival> _arrivals;   ///< The recent arrivals, oldest first.
    double _interval{1.0};           ///< Ticks between two snapshots.
    double _delay{2.0};              ///< The delay, in ticks.
    double _tickRate{60.0};          ///< The server's ticks per second.
    std::uint32_t _newest{0};        ///< The newest snapshot applied.
    std::optional<double> _display;  ///< The display clock, in ticks.
};

}  // namespace aylo::replication::client
