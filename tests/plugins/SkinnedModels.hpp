/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** SkinnedModels
*/

#pragma once

#include <array>
#include <cstddef>
#include <span>

namespace aylo::test::plugins {

// The skinned test models of data/, made by data/make_skinned.py and embedded by bin2c (null-terminated).
inline constexpr auto kSkinnedBarGlb = std::to_array<unsigned char>({
#include "skinned_bar.glb.h"
});
inline constexpr auto kSkinnedBarFbx = std::to_array<unsigned char>({
#include "skinned_bar.fbx.h"
});
inline constexpr auto kBendOnlyFbx = std::to_array<unsigned char>({
#include "bend_only.fbx.h"
});

// The root motion test model, made by data/make_root_motion.py: the bar with "Walk" (the root 2 m forward, +z) and
// "Turn" (the root 90 degrees to its left, around +y), each over one second.
inline constexpr auto kRootWalkGlb = std::to_array<unsigned char>({
#include "root_walk.glb.h"
});
// The same with a root bone lying along the ground, tail forward: its own z axis points up.
inline constexpr auto kRootLyingGlb = std::to_array<unsigned char>({
#include "root_lying.glb.h"
});

// The IK test model, made by data/make_leg.py: a leg of three bones, "Hip" (1 m up), "Knee" (0.5 m up, 0.1 m forward)
// and "Foot" (on the ground, pointing forward, +z), no clip.
inline constexpr auto kLegGlb = std::to_array<unsigned char>({
#include "leg.glb.h"
});

/// @return The bytes of an embedded file, without bin2c's null terminator.
template <std::size_t N>
std::span<const std::byte> bytesOf(const std::array<unsigned char, N>& file) {
    return std::as_bytes(std::span{file}.first(N - 1));
}

}  // namespace aylo::test::plugins
