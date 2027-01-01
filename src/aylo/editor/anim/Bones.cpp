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
#include "core/asset/AssetId.hpp"
#include "model/Clip.hpp"
#include "model/Skeleton.hpp"
#include "plugins/animation/AnimationAssets.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/capsule/Capsules.hpp"

namespace aylo::editor::anim {

std::vector<std::string> boneNamesOf(ecs::World& world, core::asset::AssetId skeleton) {
    std::vector<std::string> names;
    auto assets = world.getResources().getMut<plugins::animation::AnimationAssets>();
    const auto* entry = assets && skeleton.value != 0 ? assets->read(skeleton) : nullptr;
    if (entry == nullptr || entry->animations == nullptr) {
        return names;
    }
    for (const model::Bone& bone : entry->animations->skeleton.bones) {
        names.push_back(bone.name);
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
