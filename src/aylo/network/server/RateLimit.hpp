/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** RateLimit
*/

#pragma once

#include <chrono>
#include <cstddef>
#include <deque>
#include <optional>

#include "aylo/network/Export.hpp"
#include "aylo/network/Types.hpp"

namespace aylo::network::server {

/// @brief Lets through at most `rate` events a second on average, and `burst` at once: a token bucket. A full bucket
/// holds `burst` tokens, each event takes one, and tokens come back at `rate` a second.
class AYLO_NETWORK_API TokenBucket {
  public:
    /// @param rate The tokens that come back each second, above 0.
    /// @param burst The tokens a full bucket holds, at least 1; it starts full.
    TokenBucket(double rate, double burst) noexcept;

    /// @brief Takes a token, if there is one.
    /// @param now The current time; it never goes back.
    /// @return Whether the event may go.
    [[nodiscard]] bool take(TimePoint now) noexcept;

  private:
    double _rate;                      ///< Tokens a second.
    double _burst;                     ///< The bucket's size.
    double _tokens;                    ///< Tokens left.
    std::optional<TimePoint> _refill;  ///< When the tokens were last counted.
};

/// @brief Counts the errors of the last `window`; more than `limit` of them is too many.
class AYLO_NETWORK_API ErrorBudget {
  public:
    /// @param limit The errors allowed within the window.
    /// @param window How far back the errors count.
    ErrorBudget(std::size_t limit, std::chrono::milliseconds window) noexcept;

    /// @brief Notes an error.
    /// @param now The current time; it never goes back.
    /// @return Whether the errors of the window are now more than the limit.
    [[nodiscard]] bool note(TimePoint now);

    /// @return The errors within the window that ends at @p now.
    [[nodiscard]] std::size_t count(TimePoint now);

  private:
    std::size_t _limit;                 ///< The errors allowed.
    std::chrono::milliseconds _window;  ///< How far back they count.
    std::deque<TimePoint> _errors;      ///< When each error of the window came, oldest first.
};

}  // namespace aylo::network::server
