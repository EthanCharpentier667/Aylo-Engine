/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** RateLimit
*/

#include "aylo/network/server/RateLimit.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>

#include "aylo/network/Types.hpp"

namespace aylo::network::server {

TokenBucket::TokenBucket(const double rate, const double burst) noexcept
    : _rate{std::max(rate, 0.0)}, _burst{std::max(burst, 1.0)}, _tokens{_burst} {}

bool TokenBucket::take(const TimePoint now) noexcept {
    if (_refill && now > *_refill) {
        const double seconds = std::chrono::duration<double>{now - *_refill}.count();
        _tokens = std::min(_burst, _tokens + (seconds * _rate));
    }
    _refill = now;
    if (_tokens < 1.0) {
        return false;
    }
    _tokens -= 1.0;
    return true;
}

ErrorBudget::ErrorBudget(const std::size_t limit, const std::chrono::milliseconds window) noexcept
    : _limit{limit}, _window{window} {}

std::size_t ErrorBudget::count(const TimePoint now) {
    while (!_errors.empty() && now - _errors.front() >= _window) {
        _errors.pop_front();
    }
    return _errors.size();
}

bool ErrorBudget::note(const TimePoint now) {
    _errors.push_back(now);
    return count(now) > _limit;
}

}  // namespace aylo::network::server
