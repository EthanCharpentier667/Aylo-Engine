/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ParticlesPanel
*/

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <glm/ext/vector_float2.hpp>
#include <ios>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "MissingPlugins.hpp"
#include "Panels.hpp"
#include "aylo/contract/renderer/particle/ParticleSystemDesc.hpp"
#include "aylo/ecs/entity/Name.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/type/String.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/EditorState.hpp"
#include "editor/gui/Text.hpp"
#include "plugins/graphics/TextureAssets.hpp"
#include "plugins/graphics/VisibleArea.hpp"
#include "plugins/particle/ParticleEffect.hpp"
#include "plugins/particle/ParticleEffectAssets.hpp"
#include "plugins/particle/ParticleEmitter.hpp"
#include "plugins/particle/ParticleFile.hpp"
#include "plugins/particle/ParticlePlugin.hpp"
#include "plugins/shader/MaterialAssets.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::editor::panels {

namespace {
namespace particle = plugins::particle;
namespace renderer = contract::renderer;
constexpr float kDragSpeed = 0.05F;  ///< How much a value changes per pixel of a drag.

/// @return The name an effect was added under, or its id.
std::string nameOf(const particle::ParticleEffectAssets& effects, core::asset::AssetId id) {
    const particle::ParticleEffectAssets::Entry* entry = effects.getEntry(id);
    return entry != nullptr ? entry->path : std::format("{:016x}", id.value);
}

/// @brief Edits a range of the description.
bool editRange(const char* label, renderer::Range& range, float lowest = -FLT_MAX) {
    return ImGui::DragFloatRange2(label, &range.min, &range.max, kDragSpeed, lowest, FLT_MAX);
}

/// @brief Edits where the particles spawn.
bool editShape(renderer::EmitterShape& shape) {
    if (auto* circle = std::get_if<renderer::CircleShape>(&shape)) {
        bool changed = ImGui::DragFloat("circle radius", &circle->radius, kDragSpeed, 0.0F, FLT_MAX);
        changed = ImGui::Checkbox("on the edge only", &circle->edgeOnly) || changed;
        return changed;
    }
    if (auto* rect = std::get_if<renderer::RectShape>(&shape)) {
        return ImGui::DragFloat2("rect size", &rect->size.x, kDragSpeed, 0.0F, FLT_MAX);
    }
    gui::textDisabled("shape: a point");
    return false;
}

/// @brief Edits the description the panel shows.
/// @return Whether a value changed.
bool editDesc(renderer::ParticleSystemDesc& desc) {
    bool changed = false;
    ImGui::SeparatorText("Spawning");
    changed = ImGui::DragFloat("rate", &desc.rate, kDragSpeed * 10.0F, 0.0F, FLT_MAX) || changed;
    changed = ImGui::DragFloat("duration", &desc.duration, kDragSpeed, 0.001F, FLT_MAX) || changed;
    changed = ImGui::Checkbox("loop", &desc.loop) || changed;
    for (std::size_t index = 0; index < desc.bursts.size(); ++index) {
        renderer::ParticleBurst& burst = desc.bursts.at(index);
        ImGui::PushID(static_cast<int>(index));
        ImGui::TextUnformatted(std::format("burst {}", index).c_str());
        changed = ImGui::DragFloat("time", &burst.time, kDragSpeed, 0.0F, FLT_MAX) || changed;
        changed = ImGui::DragScalar("count", ImGuiDataType_U32, &burst.count) || changed;
        changed = ImGui::DragScalar("cycles", ImGuiDataType_U32, &burst.cycles) || changed;
        changed = ImGui::DragFloat("interval", &burst.interval, kDragSpeed, 0.0F, FLT_MAX) || changed;
        ImGui::PopID();
    }
    changed = editShape(desc.shape) || changed;
    ImGui::SeparatorText("Each particle");
    changed = editRange("lifetime", desc.lifetime, 0.001F) || changed;
    changed = editRange("speed", desc.speed) || changed;
    changed = editRange("angle", desc.angle) || changed;
    changed = editRange("rotation", desc.rotation) || changed;
    changed = editRange("angularVelocity", desc.angularVelocity) || changed;
    changed = editRange("size", desc.size, 0.0F) || changed;
    changed = ImGui::ColorEdit4("color", &desc.color.x) || changed;
    ImGui::SeparatorText("Forces");
    changed = ImGui::DragFloat2("gravity", &desc.gravity.x, kDragSpeed * 10.0F) || changed;
    changed = ImGui::DragFloat("drag", &desc.drag, kDragSpeed, 0.0F, FLT_MAX) || changed;
    gui::textDisabled(
        std::format("capacity {}; curves, texture and blending are kept as the script made them", desc.capacity));
    return changed;
}

/// @return A Luau range: a number when its ends are equal, `{ min = , max = }` otherwise.
std::string luauRange(const renderer::Range& range) {
    if (range.min == range.max) {
        return std::format("{}", range.min);
    }
    return std::format("{{ min = {}, max = {} }}", range.min, range.max);
}

/// @return The fields of `engine.assets.particle` the panel edits, as the Luau that makes them.
std::string toLuau(const std::string& name, const renderer::ParticleSystemDesc& desc) {
    std::string text = std::format("engine.assets.particle({{\n\tname = \"{}\",\n", name);
    text += std::format("\trate = {},\n\tduration = {},\n\tloop = {},\n", desc.rate, desc.duration, desc.loop);
    if (!desc.bursts.empty()) {
        text += "\tbursts = {";
        for (const renderer::ParticleBurst& burst : desc.bursts) {
            text += std::format(" {{ time = {}, count = {}, cycles = {}, interval = {} }},", burst.time, burst.count,
                                burst.cycles, burst.interval);
        }
        text += " },\n";
    }
    text += std::format("\tlifetime = {},\n\tspeed = {},\n\tangle = {},\n", luauRange(desc.lifetime),
                        luauRange(desc.speed), luauRange(desc.angle));
    text += std::format("\trotation = {},\n\tangularVelocity = {},\n\tsize = {},\n", luauRange(desc.rotation),
                        luauRange(desc.angularVelocity), luauRange(desc.size));
    text += std::format("\tcolor = {{ {}, {}, {}, {} }},\n", desc.color.x, desc.color.y, desc.color.z, desc.color.w);
    text += std::format("\tgravity = {{ x = {}, y = {} }},\n\tdrag = {},\n", desc.gravity.x, desc.gravity.y, desc.drag);
    text += "\t-- and the curves, texture and blending your script gives\n})\n";
    return text;
}

/// @brief Plays the effect @p id at the middle of the view, in place of the previous preview.
void preview(EditorState& state, core::asset::AssetId id) {
    ecs::World& world = *state.world;
    if (!state.preview.isNull() && world.isAlive(state.preview)) {
        static_cast<void>(world.despawn(state.preview));
    }
    glm::vec2 center{0.0F};
    if (const auto* visible = world.getResources().get<plugins::graphics::VisibleArea>();
        visible != nullptr && !visible->isEmpty()) {
        center = (visible->min + visible->max) * 0.5F;
    }
    state.preview =
        world.spawn(plugins::transform::Transform2D{.position = center}, particle::ParticleEmitter{.effect = id},
                    ecs::Name{.value = ecs::String{"Particle preview"}});
}

/// @return Whether the effect @p id was read from a `.particles` file, which Save writes back.
bool isEffectFile(const particle::ParticleEffectAssets& effects, core::asset::AssetId id) {
    const particle::ParticleEffectAssets::Entry* entry = effects.getEntry(id);
    return entry != nullptr && std::filesystem::path{entry->path}.extension() == particle::kParticleExtension;
}

/// @brief Writes @p effect to the file @p path of the assets, its folders made if needed.
/// @return Why it could not, or nothing.
std::optional<std::string> writeEffect(EditorState& state, const particle::ParticleEffect& effect,
                                       const std::string& path) {
    if (state.assets.empty()) {
        return "The game has no assets folder";
    }
    const std::filesystem::path relative = std::filesystem::path{path}.lexically_normal();
    if (relative.empty() || relative.is_absolute() || *relative.begin() == "..") {
        return std::format("'{}' is not a path in the assets", path);
    }
    const auto* textures = state.world->getResources().get<plugins::graphics::TextureAssets>();
    const auto* materials = state.world->getResources().get<plugins::shader::MaterialAssets>();
    if (textures == nullptr || materials == nullptr) {
        return "The game has no textures or materials to name the effect's";
    }
    const std::filesystem::path file = state.assets / relative;
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    std::ofstream out{file, std::ios::binary | std::ios::trunc};
    out << particle::describeParticleEffect(effect, *textures, *materials).write();
    if (!out) {
        return std::format("Cannot write {}", file.generic_string());
    }
    return std::nullopt;
}

/// @brief Marks the effect @p id saved.
void markEffectSaved(EditorState& state, core::asset::AssetId id) { std::erase(state.unsavedEffects, id); }

/// @brief The New and Save as popup: asks for the path of a `.particles` file, then writes the new effect, or the one
/// selected, there, reads it and selects it.
void drawEffectPopup(EditorState& state, particle::ParticleEffectAssets& effects) {
    if (std::exchange(state.openEffectPopup, false)) {
        ImGui::OpenPopup("Effect file");
    }
    if (!ImGui::BeginPopupModal("Effect file", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    ImGui::TextUnformatted(state.effectSaveAs ? "Save the effect as (in assets/):" : "New effect file (in assets/):");
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();
    }
    bool confirmed = ImGui::InputText("##path", state.effectPath.data(), state.effectPath.size(),
                                      ImGuiInputTextFlags_EnterReturnsTrue);
    confirmed = ImGui::Button("OK") || confirmed;
    ImGui::SameLine();
    const bool cancelled = ImGui::Button("Cancel");
    if (confirmed && state.effectPath.front() != '\0') {
        std::string path{state.effectPath.data()};
        if (std::filesystem::path{path}.extension() != particle::kParticleExtension) {
            path += particle::kParticleExtension;
        }
        particle::ParticleEffect effect;
        if (const particle::ParticleEffect* current =
                state.effectSaveAs && state.selectedEffect ? effects.get(*state.selectedEffect) : nullptr) {
            effect = *current;
        } else {  // something to see at once in the preview
            effect.desc.rate = 20.0F;
            effect.desc.speed = renderer::Range{.min = 20.0F, .max = 40.0F};
            effect.desc.size = renderer::Range{.min = 4.0F, .max = 4.0F};
        }
        if (const auto error = writeEffect(state, effect, path)) {
            state.refuse(*error);
        } else {
            try {
                if (state.selectedEffect && state.effectSaveAs) {
                    markEffectSaved(state, *state.selectedEffect);
                }
                state.selectedEffect = effects.reload(path);
                markEffectSaved(state, *state.selectedEffect);
                state.status = std::format("Wrote {}", path);
            } catch (const std::exception& error) {
                state.refuse(error.what());
            }
        }
    }
    if (confirmed || cancelled) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

/// @brief Asks the popup for a path, starting from @p path.
void askEffectPath(EditorState& state, bool saveAs, const std::string& path) {
    state.effectSaveAs = saveAs;
    state.effectPath.fill('\0');
    path.copy(state.effectPath.data(), state.effectPath.size() - 1);
    state.openEffectPopup = true;
}

/// @brief The list of the effects, sorted by name: a click selects one.
void drawEffectList(EditorState& state, const particle::ParticleEffectAssets& effects) {
    std::vector<core::asset::AssetId> ids = effects.getIds();
    std::ranges::sort(ids, {}, [&](core::asset::AssetId id) { return nameOf(effects, id); });
    for (const core::asset::AssetId id : ids) {
        const bool unsaved = std::ranges::find(state.unsavedEffects, id) != state.unsavedEffects.end();
        const std::string name = std::format("{}{}###{}", nameOf(effects, id), unsaved ? " *" : "", id.value);
        ImGui::BeginDisabled(effects.get(id) == nullptr);
        if (ImGui::Selectable(name.c_str(), state.selectedEffect == id)) {
            state.selectedEffect = id;
        }
        ImGui::EndDisabled();
    }
}

/// @brief The selected effect @p id: its preview buttons and its settings, changed in place.
void drawEffect(EditorState& state, particle::ParticleEffectAssets& effects, core::asset::AssetId id,
                const particle::ParticleEffect& current) {
    if (ImGui::Button("Preview")) {
        preview(state, id);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(state.preview.isNull() || !state.world->isAlive(state.preview));
    if (ImGui::Button("Stop preview")) {
        static_cast<void>(state.world->despawn(state.preview));
        state.preview = {};
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool isFile = isEffectFile(effects, id);
    ImGui::BeginDisabled(!isFile);
    if (ImGui::Button("Save")) {
        if (const auto error = writeEffect(state, current, nameOf(effects, id))) {
            state.refuse(*error);
        } else {
            markEffectSaved(state, id);
            state.status = std::format("Saved {}", nameOf(effects, id));
        }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Save as...")) {
        askEffectPath(state, true,
                      isFile ? nameOf(effects, id)
                             : std::format("particles/{}{}", nameOf(effects, id), particle::kParticleExtension));
    }
    ImGui::SameLine();
    if (ImGui::Button("Copy as Luau")) {
        ImGui::SetClipboardText(toLuau(nameOf(effects, id), current.desc).c_str());
        state.status = "The effect's Luau is on the clipboard";
    }
    gui::textDisabled(isFile ? "Save writes the file; the game reads it with engine.assets.particle(\"<path>\")."
                             : "Made by a script: Save as writes it to a file, or paste its Luau in the script.");
    particle::ParticleEffect edited = current;
    if (editDesc(edited.desc)) {
        try {
            effects.replace(id, std::move(edited));
            state.markEffectChanged(id, std::format("Edit the effect '{}'", nameOf(effects, id)));
        } catch (const std::exception& error) {
            state.refuse(error.what());
        }
    }
}
}  // namespace

void drawParticlesPanel(EditorState& state) {
    if (!state.showParticles) {
        return;
    }
    if (!ImGui::Begin("Particles", &state.showParticles)) {
        ImGui::End();
        return;
    }
    auto effects = state.world->getResources().getMut<particle::ParticleEffectAssets>();
    if (!effects) {
        ImGui::TextUnformatted("The game has no particles: list aylo.Particle in its plugins.");
        ImGui::End();
        return;
    }
    if (ImGui::BeginChild("##effects", ImVec2{ImGui::GetContentRegionAvail().x * 0.3F, 0.0F},
                          ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders)) {
        if (ImGui::Button("New...")) {
            askEffectPath(state, false, std::format("particles/effect{}", particle::kParticleExtension));
        }
        drawEffectList(state, *effects);
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##effect")) {
        const std::optional<core::asset::AssetId> selected = state.selectedEffect;
        const particle::ParticleEffect* current = selected ? effects->get(*selected) : nullptr;
        if (selected && current != nullptr) {
            drawEffect(state, *effects, *selected, *current);
        } else {
            ImGui::TextUnformatted(
                "Select an effect, or make one with New: a file, or a script's engine.assets.particle.");
        }
    }
    ImGui::EndChild();
    drawEffectPopup(state, *effects);
    ImGui::End();
}

void openEffect(EditorState& state, const std::string& path) {
    auto effects = state.world->getResources().getMut<particle::ParticleEffectAssets>();
    if (!effects) {
        const std::vector<std::string> plugins{std::string{particle::ParticlePlugin::kName}};
        addPlugins(state, plugins, path, [path = path](EditorState& next) { openEffect(next, path); });
        return;
    }
    core::asset::AssetId id = effects->load(path);
    if (effects->get(id) == nullptr) {  // it failed before: the file may be fixed since
        try {
            id = effects->reload(path);
        } catch (const std::exception& error) {
            state.refuse(error.what());
            return;
        }
    }
    state.selectedEffect = id;
    state.showParticles = true;
    ImGui::SetWindowFocus("Particles");
    state.status = std::format("Editing {}", path);
}

}  // namespace aylo::editor::panels
