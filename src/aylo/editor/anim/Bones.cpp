/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** Bones
*/

#include "Bones.hpp"

#include <algorithm>
#include <cctype>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "aylo/model/Clip.hpp"  // IWYU pragma: keep (Animations whole)
#include "aylo/model/Skeleton.hpp"
#include "core/asset/AssetId.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/capsule/Capsules.hpp"

namespace aylo::editor::anim {

const model::Skeleton* skeletonOf(ecs::World& world, core::asset::AssetId skeleton) {
    auto assets = world.getResources().getMut<plugins::animation::AnimationAssets>();
    const auto* entry = assets && skeleton.value != 0 ? assets->read(skeleton) : nullptr;
    return entry != nullptr && entry->animations != nullptr ? &entry->animations->skeleton : nullptr;
}

std::vector<std::string> boneNamesOf(ecs::World& world, core::asset::AssetId skeleton) {
    std::vector<std::string> names;
    if (const model::Skeleton* read = skeletonOf(world, skeleton)) {
        for (const model::Bone& bone : read->bones) {
            names.push_back(bone.name);
        }
    }
    return names;
}

std::string boneNameOf(std::span<const std::string> bones, core::asset::AssetId bone) {
    const auto found = std::ranges::find_if(
        bones, [bone](const std::string& name) { return plugins::animation::boneId(name) == bone; });
    return found != bones.end() ? *found : std::string{};
}

core::asset::AssetId chooseBone(ecs::World& world, const std::string& name) {
    const core::asset::AssetId bone = plugins::animation::boneId(name);
    if (auto capsules = world.getResources().getMut<plugins::capsule::Capsules>()) {
        capsules->rememberAssetPath(bone, name);
    }
    return bone;
}

bool matchesSearch(std::string_view name, std::string_view search) {
    const auto same = [](unsigned char left, unsigned char right) { return std::tolower(left) == std::tolower(right); };
    return !std::ranges::search(name, search, same).empty() || search.empty();
}

}  // namespace aylo::editor::anim
