/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** AudioPlugin
*/

#include "plugins/audio/AudioPlugin.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <glm/ext/vector_float2.hpp>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "aylo/contract/audiodevice/AudioTypes.hpp"
#include "aylo/contract/audiodevice/IAudioDevice.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/event/Events.hpp"
#include "aylo/ecs/hierarchy/Parent.hpp"
#include "aylo/ecs/query/Query.hpp"
#include "aylo/ecs/query/QueryTerms.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/Phase.hpp"
#include "aylo/ecs/schedule/Schedule.hpp"
#include "aylo/ecs/system/EventReader.hpp"
#include "aylo/ecs/system/EventWriter.hpp"
#include "aylo/ecs/system/ResourceParam.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "core/asset/AssetId.hpp"
#include "core/config/Settings.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/AssetLoaders.hpp"
#include "plugins/audio/AudioAssets.hpp"
#include "plugins/audio/AudioCalls.hpp"
#include "plugins/audio/AudioConfig.hpp"
#include "plugins/audio/AudioEvents.hpp"
#include "plugins/audio/AudioListener.hpp"
#include "plugins/audio/AudioRegistry.hpp"
#include "plugins/audio/AudioResources.hpp"
#include "plugins/audio/AudioSource.hpp"
#include "plugins/audio/AudioVolumes.hpp"
#include "plugins/audio/Spatial3D.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace aylo::plugins::audio {
namespace {
/// @brief The entities that hear: the first one placed is the listener.
using Listeners =
    ecs::Query<ecs::Optional<const transform::GlobalTransform2D>, ecs::Optional<const transform::Transform2D>,
               ecs::Optional<const ecs::Parent>, ecs::With<AudioListener>>;

/// @return Where an entity is: its GlobalTransform2D, or its Transform2D while it has no GlobalTransform2D yet (spawned
/// this frame: the TransformPlugin's commands give it one at the end of PostUpdate); nothing if it has neither, or for
/// such a new entity with a parent, whose Transform2D is not a place in the world.
[[nodiscard]] std::optional<glm::vec2> positionOf(const transform::GlobalTransform2D* global,
                                                  const transform::Transform2D* local, const ecs::Parent* parent) {
    if (global != nullptr) {
        return global->position;
    }
    if (local != nullptr && parent == nullptr) {
        return local->position;
    }
    return std::nullopt;
}

/// @return Where the listener is, or nothing if no entity with an AudioListener is placed.
[[nodiscard]] std::optional<glm::vec2> findListener(Listeners& listeners) {
    for (auto [entity, global, local, parent] : listeners) {
        if (const std::optional<glm::vec2> position = positionOf(global, local, parent)) {
            return position;
        }
    }
    return std::nullopt;
}

/// @brief The entities that hear in 3D: the first one placed is the 3D listener.
using Listeners3D =
    ecs::Query<ecs::Optional<const transform::GlobalTransform3D>, ecs::Optional<const transform::Transform3D>,
               ecs::Optional<const ecs::Parent>, ecs::With<AudioListener>>;

/// @return Where the 3D listener is and faces: the pose `aylo.audio.setListener3D` gave, else the first entity with an
/// AudioListener and a GlobalTransform3D (or a Transform3D and no parent, the frame it spawns); nothing without one.
[[nodiscard]] std::optional<ListenerPose3D> findListener3D(const Audio& audio, Listeners3D& listeners) {
    if (audio.listener3D) {
        return audio.listener3D;
    }
    for (auto [entity, global, local, parent] : listeners) {
        if (global != nullptr) {
            return ListenerPose3D{.position = global->position, .rotation = global->rotation};
        }
        if (local != nullptr && parent == nullptr) {
            return ListenerPose3D{.position = local->position, .rotation = local->rotation};
        }
    }
    return std::nullopt;
}

/// @return How the 3D listener hears a sound at @p place: centred at full volume without a listener.
[[nodiscard]] Spatial3D hear(const SoundPlace3D& place, const std::optional<ListenerPose3D>& listener) noexcept {
    return listener ? spatialize(place, *listener) : Spatial3D{};
}

/// @return The pan of a sound at @p position for a listener at @p listener: -1 left, 0 centre, 1 right; 0 when either
/// is unknown.
[[nodiscard]] float panOf(std::optional<glm::vec2> position, std::optional<glm::vec2> listener, float panDistance) {
    if (!position || !listener) {
        return 0.0F;
    }
    return std::clamp((position->x - listener->x) / panDistance, -1.0F, 1.0F);
}

/// @brief Gives the device the volumes that differ from those it has (all of them the first time).
void applyVolumes(Audio& audio, const plugins::audio::AudioVolumes& volumes) {
    const std::optional<plugins::audio::AudioVolumes> applied = audio.appliedVolumes;
    if (!applied || applied->master != volumes.master) {
        audio.device->setMasterVolume(volumes.master);
    }
    if (!applied || applied->music != volumes.music) {
        audio.device->setBusVolume(contract::audiodevice::Bus::kMusic, volumes.music);
    }
    if (!applied || applied->effects != volumes.effects) {
        audio.device->setBusVolume(contract::audiodevice::Bus::kEffects, volumes.effects);
    }
    audio.appliedVolumes = volumes;
}

/// @brief Stops the current music, if one plays, fading out over @p fadeOut seconds.
void stopMusic(Audio& audio, float fadeOut) {
    if (audio.music != contract::audiodevice::VoiceId{}) {
        audio.device->stop(audio.music, fadeOut);
        audio.music = {};
    }
}

/// @brief Startup: creates the device the configuration names, and starts the volumes from the config.
void createDevice(ecs::NonSendMut<AudioSetup> setup, ecs::NonSendMut<Audio> audio,
                  ecs::ResMut<plugins::audio::AudioVolumes> volumes) {
    const plugins::audio::AudioConfig config =
        plugins::audio::AudioConfig::fromSettings(setup->settings.section("audio"));
    audio->device = setup->registry->createDevice(setup->settings);
    audio->panDistance = config.panDistance;
    *volumes = config.volume;
    applyVolumes(*audio, *volumes);
}

/// @brief PostUpdate: destroys the unloaded sounds and loads the queued ones.
void loadSounds(ecs::NonSendMut<Audio> audio, ecs::ResMut<AudioAssets> sounds) {
    if (audio->device) {
        updateSounds(*sounds, *audio->device);
    }
}

/// @brief Starts the pending music if its sound is loaded, crossfading from the current track; forgets it if its sound
/// failed or was never asked for.
void startPendingMusic(Audio& audio, const AudioAssets& sounds) {
    if (!audio.pendingMusic) {
        return;
    }
    const PlayMusic music = *audio.pendingMusic;
    if (const std::optional<contract::audiodevice::SoundId> sound = sounds.getSound(music.sound)) {
        stopMusic(audio, music.crossfade);
        audio.music = audio.device->play(
            *sound, contract::audiodevice::PlayParams{
                        .bus = contract::audiodevice::Bus::kMusic, .loop = true, .fadeIn = music.crossfade});
        audio.pendingMusic.reset();
        return;
    }
    const AudioAssets::Entry* entry = sounds.get(music.sound);
    if (entry == nullptr || entry->state == SoundState::kFailed) {
        std::cerr << "[AudioPlugin] The music " << (entry != nullptr ? entry->path : "asked for")
                  << " cannot play: its sound is not loaded\n";
        audio.pendingMusic.reset();
    }
}

/// @brief Plays one PlaySound whose sound is loaded: panned in 2D from @p listener, or for a 3D one, panned and
/// attenuated for @p listener3D and followed by aylo.audio.placed.
void playOne(Audio& audio, contract::audiodevice::SoundId sound, const PlaySound& event,
             const std::optional<glm::vec2>& listener, const std::optional<ListenerPose3D>& listener3D) {
    float pan = panOf(event.position, listener, audio.panDistance);
    float volume = event.volume;
    if (event.place3D) {
        const Spatial3D heard = hear(*event.place3D, listener3D);
        pan = heard.pan;
        volume *= heard.gain;
    }
    const contract::audiodevice::VoiceId voice =
        audio.device->play(sound, contract::audiodevice::PlayParams{.bus = event.bus,
                                                                    .volume = volume,
                                                                    .pitch = event.pitch,
                                                                    .pan = pan,
                                                                    .loop = event.loop,
                                                                    .startAt = event.startAt,
                                                                    .lowpass = event.lowpass});
    if (event.voice != 0) {
        audio.scripted.insert_or_assign(event.voice, ScriptedVoice{.voice = voice, .sound = event.sound});
    }
    if (event.place3D) {
        audio.placed.push_back(
            PlacedVoice{.voice = voice, .script = event.voice, .place = *event.place3D, .volume = event.volume});
    }
}

/// @brief Applies a ControlVoice to the voice a script started, if it still plays.
void control(Audio& audio, const ControlVoice& event) {
    const auto found = audio.scripted.find(event.voice);
    if (found == audio.scripted.end()) {
        return;
    }
    if (const std::optional<float> volume = event.volume) {
        audio.device->setVolume(found->second.voice, *volume);
        // A 3D voice keeps it as its volume before the distance: aylo.audio.placed applies both this frame.
        for (PlacedVoice& placed : audio.placed) {
            if (placed.script == event.voice) {
                placed.volume = *volume;
            }
        }
    }
    if (const std::optional<float> lowpass = event.lowpass) {
        audio.device->setLowpass(found->second.voice, *lowpass);
    }
    if (event.stop) {
        audio.device->stop(found->second.voice, event.fadeOut);
        audio.scripted.erase(found);
    }
}

/// @brief PostUpdate: plays the one-shot sounds, then the music events.
void playEvents(ecs::NonSendMut<Audio> audio, ecs::Res<AudioAssets> sounds, ecs::EventReader<PlaySound> playSounds,
                ecs::EventReader<ControlVoice> controls, ecs::EventReader<StopMusic> stopMusics,
                ecs::EventReader<PlayMusic> playMusics, Listeners listeners, Listeners3D listeners3D) {
    if (!audio->device) {
        return;
    }
    const std::optional<glm::vec2> listener = findListener(listeners);
    const std::optional<ListenerPose3D> listener3D = findListener3D(*audio, listeners3D);
    for (const PlaySound& event : playSounds) {
        if (const std::optional<contract::audiodevice::SoundId> sound = sounds->getSound(event.sound)) {
            playOne(*audio, *sound, event, listener, listener3D);
        } else if (event.voice != 0) {
            // Dropped, but the script that waits for its end must still hear of it: a stale voice ends at once.
            audio->scripted.insert_or_assign(event.voice, ScriptedVoice{.sound = event.sound});
        }
    }
    for (const ControlVoice& event : controls) {
        control(*audio, event);
    }
    for (const StopMusic& event : stopMusics) {
        stopMusic(*audio, event.fadeOut);
        audio->pendingMusic.reset();
    }
    for (const PlayMusic& event : playMusics) {
        audio->pendingMusic = event;
    }
    startPendingMusic(*audio, *sounds);
}

/// @brief PostUpdate: keeps one voice per AudioSource, and stops the voices of the sources that went.
void followSources(
    ecs::NonSendMut<Audio> audio, ecs::Res<AudioAssets> sounds,
    ecs::Query<const AudioSource, ecs::Optional<const transform::GlobalTransform2D>,
               ecs::Optional<const transform::Transform2D>, ecs::Optional<const ecs::Parent>, ecs::Enabled>
        sources,
    Listeners listeners) {
    if (!audio->device) {
        return;
    }
    contract::audiodevice::IAudioDevice& device = *audio->device;
    const std::optional<glm::vec2> listener = findListener(listeners);
    std::unordered_map<ecs::Entity, SourceVoice> kept;
    for (auto [entity, source, global, local, parent] : sources) {
        const std::optional<glm::vec2> position = source.spatial ? positionOf(global, local, parent) : std::nullopt;
        const float pan = panOf(position, listener, audio->panDistance);
        const auto known = audio->sources.find(entity);
        if (known != audio->sources.end() && known->second.sound == source.sound) {
            device.setVolume(known->second.voice, source.volume);
            device.setPitch(known->second.voice, source.pitch);
            device.setPan(known->second.voice, pan);
            kept.emplace(entity, known->second);
            continue;
        }
        if (known != audio->sources.end()) {
            device.stop(known->second.voice);
        }
        const std::optional<contract::audiodevice::SoundId> sound = sounds->getSound(source.sound);
        if (!sound) {
            continue;
        }
        const contract::audiodevice::VoiceId voice = device.play(
            *sound,
            contract::audiodevice::PlayParams{
                .bus = source.bus, .volume = source.volume, .pitch = source.pitch, .pan = pan, .loop = source.loop});
        kept.emplace(entity, SourceVoice{.voice = voice, .sound = source.sound});
    }
    for (const auto& [entity, gone] : audio->sources) {
        if (!kept.contains(entity)) {
            device.stop(gone.voice);
        }
    }
    audio->sources = std::move(kept);
}

/// @brief PostUpdate: pans and attenuates each 3D voice for where the 3D listener is now, and forgets those that ended.
void followPlaced(ecs::NonSendMut<Audio> audio, Listeners3D listeners3D) {
    if (!audio->device) {
        return;
    }
    contract::audiodevice::IAudioDevice& device = *audio->device;
    std::erase_if(audio->placed, [&device](const PlacedVoice& placed) { return !device.isPlaying(placed.voice); });
    const std::optional<ListenerPose3D> listener3D = findListener3D(*audio, listeners3D);
    for (const PlacedVoice& placed : audio->placed) {
        const Spatial3D heard = hear(placed.place, listener3D);
        device.setPan(placed.voice, heard.pan);
        device.setVolume(placed.voice, placed.volume * heard.gain);
    }
}

/// @brief PostUpdate: applies the volumes that changed, lets the backend reclaim its voices, then sends a
/// SoundFinished for each script voice that ended.
void updateDevice(ecs::NonSendMut<Audio> audio, ecs::Res<plugins::audio::AudioVolumes> volumes,
                  ecs::EventWriter<SoundFinished> finished) {
    if (!audio->device) {
        return;
    }
    applyVolumes(*audio, *volumes);
    audio->device->update();
    std::erase_if(audio->scripted, [&](const auto& entry) {
        if (audio->device->isPlaying(entry.second.voice)) {
            return false;
        }
        finished.send(SoundFinished{.voice = entry.first, .sound = entry.second.sound});
        return true;
    });
}
}  // namespace

AudioPlugin::AudioPlugin(std::unique_ptr<plugins::audio::AudioRegistry> registry, core::config::Settings settings)
    : _registry{std::move(registry)}, _settings{std::move(settings)} {}

std::string_view AudioPlugin::getName() const noexcept { return kName; }

std::span<const std::string_view> AudioPlugin::getDependencies() const noexcept {
    static constexpr std::array<std::string_view, 1> kDependencies{transform::TransformPlugin::kName};
    return kDependencies;
}

void AudioPlugin::build(ecs::App& app) {
    ecs::Events& events = app.getWorld().getEvents();
    static_cast<void>(events.registerType<PlaySound>());
    static_cast<void>(events.registerType<ControlVoice>());
    static_cast<void>(events.registerType<SoundFinished>());
    static_cast<void>(events.registerType<PlayMusic>());
    static_cast<void>(events.registerType<StopMusic>());

    ecs::Resources& resources = app.getWorld().getResources();
    resources.insertNonSend(AudioSetup{.registry = std::move(_registry), .settings = std::move(_settings)});
    resources.insertNonSend(Audio{});
    resources.insertIfAbsent<AudioAssets>();
    resources.getMut<AudioAssets>()->setSource(assetSourceOf(resources));
    // A sound a capsule names is loaded as engine.assets.sound would, decoded once (AssetLoaders.hpp): a music meant
    // to stream is loaded by a script first, whose options the second load keeps.
    addAssetLoader(resources, {".wav", ".mp3", ".ogg", ".flac"}, [&resources](const std::filesystem::path& path) {
        static_cast<void>(resources.requireMut<AudioAssets>()->load(path));
    });
    resources.insertIfAbsent<plugins::audio::AudioVolumes>();
    static_cast<void>(app.getWorld().getComponents().registerType<AudioSource>());
    static_cast<void>(app.getWorld().getComponents().registerType<AudioListener>());
    addAudioCalls(app);

    app.addSystem(ecs::Phase::kStartup, std::string{kCreateSystem}, &createDevice).setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kSoundsSystem}, &loadSounds).setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kPlaySystem}, &playEvents)
        .after(std::string{kSoundsSystem})
        .after(std::string{plugins::transform::TransformPlugin::kPropagateSystem})
        .setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kSourcesSystem}, &followSources)
        .after(std::string{kPlaySystem})
        .setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kPlacedSystem}, &followPlaced)
        .after(std::string{kSourcesSystem})
        .setSide(ecs::Side::kClient);
    app.addSystem(ecs::Phase::kPostUpdate, std::string{kUpdateSystem}, &updateDevice)
        .after(std::string{kPlacedSystem})
        .setSide(ecs::Side::kClient);
}
}  // namespace aylo::plugins::audio
