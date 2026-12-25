/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** LevelChoice
*/

#include "plugins/mesh/LevelChoice.hpp"

#include <cmath>
#include <cstddef>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <limits>
#include <span>
#include <variant>

#include "aylo/contract/renderer/view/View3D.hpp"

namespace aylo::plugins::mesh {

float defaultLevelSize(std::size_t level) noexcept {
    constexpr float kFirst = 0.3F;
    constexpr float kRatio = 1.0F / 3.0F;
    return kFirst * std::pow(kRatio, static_cast<float>(level));
}

float sizeInView(const contract::renderer::View3D& view, const glm::vec3& center, float length) noexcept {
    if (const auto* flat = std::get_if<contract::renderer::Orthographic3D>(&view.projection)) {
        return flat->height > 0.0F ? length / flat->height : std::numeric_limits<float>::infinity();
    }
    const auto* perspective = std::get_if<contract::renderer::Perspective>(&view.projection);
    const float angle =
        perspective != nullptr ? perspective->fieldOfView : contract::renderer::Perspective{}.fieldOfView;
    const float shown = 2.0F * glm::distance(center, view.position) * std::tan(angle * 0.5F);
    return shown > 0.0F ? length / shown : std::numeric_limits<float>::infinity();
}

std::size_t chooseLevel(float size, std::span<const float> sizes, std::size_t lower, std::size_t previous) noexcept {
    std::size_t level = 0;
    while (level <= lower) {
        const std::span<const float> given = level < sizes.size() ? sizes.subspan(level, 1) : std::span<const float>{};
        if (given.empty() && level == lower) {
            break;
        }
        const float under = given.empty() ? defaultLevelSize(level) : given.front();
        if (!(size < (level < previous ? under * kLevelHysteresis : under))) {
            break;
        }
        ++level;
    }
    return level;
}

}  // namespace aylo::plugins::mesh
