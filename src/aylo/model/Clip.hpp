/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** Clip
*/

#pragma once

#include <cstdint>
#include <glm/ext/vector_float4.hpp>
#include <string>
#include <vector>

#include "aylo/model/Skeleton.hpp"

namespace aylo::model {

/// @brief What a track moves of its bone.
enum class TrackTarget : std::uint8_t {
    kTranslation,  ///< Its position: values are (x, y, z, 0).
    kRotation,     ///< Its rotation: values are quaternions (x, y, z, w).
    kScale,        ///< Its scale: values are (x, y, z, 0).
};

/// @brief How a track goes from one key to the next.
enum class Interpolation : std::uint8_t {
    kStep,         ///< It keeps a key's value until the next key.
    kLinear,       ///< A straight line (a rotation: a spherical one).
    kCubicSpline,  ///< A Hermite curve: each key has three values, its in-tangent, its value and its out-tangent.
};

/// @brief The keys of one property of one bone.
struct Track {
    std::uint32_t bone{0};                                ///< The bone it moves, in the skeleton of its file.
    TrackTarget target{TrackTarget::kTranslation};        ///< What it moves.
    Interpolation interpolation{Interpolation::kLinear};  ///< Between its keys.
    std::vector<float> times;                             ///< Seconds from the start of the clip, increasing.
    std::vector<glm::vec4> values;  ///< One per key, three for a cubic spline (in-tangent, value, out-tangent).
};

/// @brief One animation of a file: what its bones do over time.
struct Clip {
    std::string name;           ///< Its name in the file, or "animation<n>" for one without a name.
    float duration{0.0F};       ///< Seconds, the time of its last key.
    std::vector<Track> tracks;  ///< Its tracks, any order.
};

/// @brief The animations of a model file: its skeleton and its clips, whose tracks name the bones of that skeleton.
/// @details Read without the geometry, so a file of animations only (one Mixamo clip per file) is one too.
struct Animations {
    Skeleton skeleton;        ///< The bones the clips move.
    std::vector<Clip> clips;  ///< In the file's order.
};

}  // namespace aylo::model
