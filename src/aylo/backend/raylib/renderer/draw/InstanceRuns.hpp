/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** InstanceRuns
*/

#pragma once

#include <cstddef>
#include <span>

#include "aylo/contract/renderer/drawing/StaticMesh.hpp"
#include "backend/raylib/Export.hpp"

namespace aylo::backend::raylib::renderer::draw {

/// @return How many of the first @p draws can be drawn by one instanced call per part: those that follow the first with
/// its mesh and its colour, none of them in a pose (its joints are uniforms, the same for a whole call). 0 for none.
/// Only draws that follow each other: the renderer blends them as they come, so their order is kept.
[[nodiscard]] AYLO_BACKEND_RAYLIB_API std::size_t instanceRunOf(
    std::span<const contract::renderer::StaticMeshDraw> draws) noexcept;

}  // namespace aylo::backend::raylib::renderer::draw
