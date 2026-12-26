/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** InstanceRuns
*/

#include "InstanceRuns.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <span>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"

namespace aylo::backend::raylib::renderer::draw {

std::size_t instanceRunOf(std::span<const contract::renderer::StaticMeshDraw> draws) noexcept {
    if (draws.empty()) {
        return 0;
    }
    const contract::renderer::StaticMeshDraw& first = draws.front();
    if (!first.joints.empty()) {
        return 1;
    }
    const auto end = std::ranges::find_if(draws, [&first](const contract::renderer::StaticMeshDraw& draw) {
        return draw.mesh != first.mesh || draw.color != first.color || !draw.joints.empty();
    });
    return static_cast<std::size_t>(std::distance(draws.begin(), end));
}

}  // namespace aylo::backend::raylib::renderer::draw
