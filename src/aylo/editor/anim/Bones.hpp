/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** Bones
*/

#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/asset/AssetId.hpp"
#include "editor/Export.hpp"

namespace aylo::ecs {
class World;
}  // namespace aylo::ecs

namespace aylo::model {
struct Skeleton;
}  // namespace aylo::model

/// @brief The bones of a model by their names, which the panels offer where a component or a graph names one: an id is
/// a hash, and nobody knows the names of a rig by heart.
namespace aylo::editor::anim {

/// @return The skeleton of the model file @p skeleton, its file read now if it was not; null when it is none, unknown
/// or could not be read.
[[nodiscard]] AYLO_EDITOR_API const model::Skeleton* skeletonOf(ecs::World& world, core::asset::AssetId skeleton);

/// @return The names of the bones of the model file @p skeleton, a parent before its children, its file read now if it
/// was not; empty when it is none, unknown or could not be read.
[[nodiscard]] AYLO_EDITOR_API std::vector<std::string> boneNamesOf(ecs::World& world, core::asset::AssetId skeleton);

/// @return The name of @p bones whose boneId() is @p bone; empty when none is.
[[nodiscard]] AYLO_EDITOR_API std::string boneNameOf(std::span<const std::string> bones, core::asset::AssetId bone);

/// @return The boneId() of @p name, for a component to hold. The capsules remember the name: a saved one writes it, as
/// it does the path of a file, and not the id.
[[nodiscard]] AYLO_EDITOR_API core::asset::AssetId chooseBone(ecs::World& world, const std::string& name);

/// @return Whether the bone @p name is among those searched with @p search: it holds it, whatever the case; every bone
/// holds an empty one.
[[nodiscard]] AYLO_EDITOR_API bool matchesSearch(std::string_view name, std::string_view search);

}  // namespace aylo::editor::anim
