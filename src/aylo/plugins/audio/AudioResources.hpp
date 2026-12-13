/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AudioResources
*/

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include "aylo/contract/audiodevice/AudioTypes.hpp"
#include "aylo/contract/audiodevice/IAudioDevice.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/ResourceTraits.hpp"
#include "core/asset/AssetId.hpp"
#include "core/config/Settings.hpp"
#include "plugins/AssetIdReflection.hpp"  // IWYU pragma: keep
#include "plugins/audio/AudioEvents.hpp"
#include "plugins/audio/AudioReflection.hpp"  // IWYU pragma: keep
#include "plugins/audio/AudioRegistry.hpp"
#include "plugins/audio/AudioVolumes.hpp"
#include "plugins/audio/Spatial3D.hpp"

namespace aylo::plugins::audio {
/// @brief The voice an AudioSource plays, kept by the audio plugin.
struct SourceVoice {
    contract::audiodevice::VoiceId voice;  ///< Stale once a one-shot source ended.
    core::asset::AssetId sound;            ///< The sound it was started with: another one restarts the voice.
};

/// @brief A voice a script started, kept by the audio plugin until it ends or the script stops it.
struct ScriptedVoice {
    contract::audiodevice::VoiceId voice;  ///< Stale if it could not play: then it ends at once.
    core::asset::AssetId sound;            ///< The sound it plays, for SoundFinished.
};

/// @brief A voice that plays from a place in 3D: its pan and volume follow the 3D listener every frame.
struct PlacedVoice {
    contract::audiodevice::VoiceId voice;  ///< Stale once it ended: then forgotten.
    std::uint32_t script{0};               ///< The script's id of the voice (`aylo.audio.playSound3D`).
    SoundPlace3D place;                    ///< Where it plays from.
    float volume{1.0F};                    ///< Its volume before the distance: the call's, then setVolume's.
};

/// @brief The started audio device and what the audio plugin plays on it, as the main-thread resource "aylo.Audio":
/// the backends' libraries must be called from one thread.
/// @details Null until the Startup system created the device, and on a server, which never does. Its moves are declared
/// noexcept: MSVC's std::unordered_map may throw when moved (it allocates a sentinel node), and a resource must not.
struct Audio {
    Audio() = default;
    ~Audio() = default;
    Audio(const Audio& other) = delete;
    Audio& operator=(const Audio& other) = delete;
    Audio(Audio&& other) noexcept = default;
    Audio& operator=(Audio&& other) noexcept = default;

    std::unique_ptr<contract::audiodevice::IAudioDevice> device;  ///< The backend the config names.
    float panDistance{400.0F};                                    ///< From AudioConfig.
    std::unordered_map<ecs::Entity, SourceVoice> sources;         ///< The voice of each AudioSource that started.
    std::unordered_map<std::uint32_t, ScriptedVoice> scripted;    ///< Script voice id -> its voice.
    std::uint32_t nextVoice{1};                                   ///< The script id of the next voice.
    contract::audiodevice::VoiceId music;                         ///< The current music track.
    std::optional<PlayMusic> pendingMusic;                        ///< A PlayMusic waiting for its sound to load.
    std::optional<plugins::audio::AudioVolumes> appliedVolumes;  ///< The volumes the device has; none before the first.
    std::vector<PlacedVoice> placed;                             ///< The 3D voices still playing.
    std::optional<ListenerPose3D>
        listener3D;  ///< Set by `aylo.audio.setListener3D`: wins over an AudioListener entity.
};
AYLO_ECS_RESOURCE(Audio, "aylo.Audio");

/// @brief What the Startup system needs to create the device: the registered backends, and the configuration naming
/// the one to start. Inserted by AudioPlugin::build(), which opens nothing itself.
struct AudioSetup {
    std::unique_ptr<plugins::audio::AudioRegistry> registry;  ///< The backends by name.
    core::config::Settings settings;                          ///< `audio`, and a section per backend.
};
AYLO_ECS_RESOURCE(AudioSetup, "aylo.AudioSetup");
}  // namespace aylo::plugins::audio
