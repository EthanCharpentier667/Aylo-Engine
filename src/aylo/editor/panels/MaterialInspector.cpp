/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** MaterialInspector
*/

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <ios>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "AssetChoices.hpp"
#include "AssetKind.hpp"
#include "FieldEditor.hpp"
#include "MissingPlugins.hpp"
#include "Panels.hpp"
#include "aylo/contract/renderer/shaders/CompiledShader.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "editor/EditorState.hpp"
#include "editor/gui/Shortcut.hpp"
#include "editor/gui/Text.hpp"
#include "plugins/graphics/TextureAssets.hpp"
#include "plugins/shader/BuiltinShaders.hpp"
#include "plugins/shader/Material.hpp"
#include "plugins/shader/MaterialAssets.hpp"
#include "plugins/shader/MaterialFile.hpp"
#include "plugins/shader/RenderStateNames.hpp"
#include "plugins/shader/ShaderAssets.hpp"
#include "plugins/shader/ShaderPlugin.hpp"

namespace aylo::editor::panels {

namespace {
namespace shader = plugins::shader;
namespace cr = contract::renderer;

/// @brief The game's shaders, materials and textures; null members when the game has no ShaderPlugin.
struct MaterialResources {
    shader::ShaderAssets* shaders{nullptr};
    shader::MaterialAssets* materials{nullptr};
    plugins::graphics::TextureAssets* textures{nullptr};

    [[nodiscard]] bool complete() const noexcept {
        return shaders != nullptr && materials != nullptr && textures != nullptr;
    }
};

/// @return The resources a material needs, from @p state's world.
MaterialResources resourcesOf(const EditorState& state) {
    ecs::Resources& resources = state.world->getResources();
    auto shaders = resources.getMut<shader::ShaderAssets>();
    auto materials = resources.getMut<shader::MaterialAssets>();
    auto textures = resources.getMut<plugins::graphics::TextureAssets>();
    return MaterialResources{.shaders = shaders ? &*shaders : nullptr,
                             .materials = materials ? &*materials : nullptr,
                             .textures = textures ? &*textures : nullptr};
}

/// @return Whether a value named @p name holds a colour, so it is edited with a colour picker.
bool isColour(std::string_view name) {
    std::string lowered{name};
    std::ranges::transform(lowered, lowered.begin(), [](unsigned char letter) { return std::tolower(letter); });
    return lowered.contains("color") || lowered.contains("colour") || lowered.contains("tint");
}

/// @return The value @p declared has in @p material, or the shader's default.
shader::MaterialValue currentValue(const shader::Material& material, const cr::CompiledShader& compiled,
                                   const cr::ShaderValue& declared) {
    const auto set = std::ranges::find(material.values, declared.name, &shader::Material::Value::name);
    if (set != material.values.end()) {
        return set->value;
    }
    const auto read = [&compiled, &declared]<typename T>(T value) {
        if (declared.offset + sizeof(T) <= compiled.materialDefaults.size()) {
            std::memcpy(&value, std::next(compiled.materialDefaults.data(), declared.offset), sizeof(T));
        }
        return value;
    };
    switch (declared.type) {
        case cr::ShaderValueType::kFloat:
            return read(0.0F);
        case cr::ShaderValueType::kVec2:
            return read(glm::vec2{0.0F});
        case cr::ShaderValueType::kVec3:
            return read(glm::vec3{0.0F});
        case cr::ShaderValueType::kVec4:
            return read(glm::vec4{0.0F});
        case cr::ShaderValueType::kInt:
            return read(std::int32_t{0});
    }
    return 0.0F;
}

/// @brief Shows a value with the widget of its type. @return Whether it changed.
bool editValue(const std::string& name, shader::MaterialValue& value) {
    constexpr float kSpeed = 0.01F;
    return std::visit(
        [&name](auto& held) {
            using Held = std::decay_t<decltype(held)>;
            if constexpr (std::is_same_v<Held, float>) {
                return ImGui::DragFloat(name.c_str(), &held, kSpeed);
            } else if constexpr (std::is_same_v<Held, std::int32_t>) {
                return ImGui::DragInt(name.c_str(), &held);
            } else if constexpr (std::is_same_v<Held, glm::vec2>) {
                return ImGui::DragFloat2(name.c_str(), glm::value_ptr(held), kSpeed);
            } else if constexpr (std::is_same_v<Held, glm::vec3>) {
                return isColour(name) ? ImGui::ColorEdit3(name.c_str(), glm::value_ptr(held))
                                      : ImGui::DragFloat3(name.c_str(), glm::value_ptr(held), kSpeed);
            } else {
                return isColour(name) ? ImGui::ColorEdit4(name.c_str(), glm::value_ptr(held))
                                      : ImGui::DragFloat4(name.c_str(), glm::value_ptr(held), kSpeed);
            }
        },
        value);
}

/// @return The asset file dropped on the last item, if it is of @p kind.
std::optional<std::string> droppedFile(AssetKind kind) {
    std::optional<std::string> dropped;
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kAssetPayload)) {
            std::string path{static_cast<const char*>(payload->Data), static_cast<std::size_t>(payload->DataSize)};
            if (kindOf(path, false) == kind) {
                dropped = std::move(path);
            }
        }
        ImGui::EndDragDropTarget();
    }
    return dropped;
}

/// @return The id of the material shown, read from its file the first time; nothing if it cannot be.
std::optional<core::asset::AssetId> loadShown(EditorState& state, const MaterialResources& resources) {
    const core::asset::AssetId id = core::asset::AssetId::fromPath(state.inspectedMaterial);
    if (resources.materials->get(id) != nullptr) {
        return id;
    }
    try {
        return shader::loadMaterialFile(state.inspectedMaterial, *resources.shaders, *resources.materials,
                                        *resources.textures);
    } catch (const core::asset::exceptions::AssetLoadException& error) {
        state.materialError = error.what();
        return std::nullopt;
    }
}

/// @brief Gives the material shown the shader @p path. The values and textures the new one also declares stay; the
/// others go, or the material could not be drawn (shader::fitMaterial()).
void changeShader(EditorState& state, const MaterialResources& resources, const shader::Material& material,
                  const std::string& path) {
    shader::Material changed = material;
    changed.shader = resources.shaders->load(path);
    if (changed.shader == material.shader) {
        return;
    }
    std::size_t dropped = 0;
    if (const cr::CompiledShader* compiled = resources.shaders->get(changed.shader)) {
        shader::FittedMaterial fitted = shader::fitMaterial(*compiled, std::move(changed));
        changed = std::move(fitted.material);
        dropped = fitted.dropped.size();
    }
    static_cast<void>(resources.materials->define(state.inspectedMaterial, std::move(changed)));
    state.markMaterialChanged(std::format("Change the shader to {}", path));
    state.status = dropped == 0 ? std::format("{} uses {}", state.inspectedMaterial, path)
                                : std::format("{} uses {}: {} value{} it does not have went away",
                                              state.inspectedMaterial, path, dropped, dropped == 1 ? "" : "s");
}

/// @brief The shader row: a list of the engine's and the game's, and where a file can be dropped.
void drawShader(EditorState& state, const MaterialResources& resources, const shader::Material& material) {
    const shader::ShaderAssets::Entry* entry = resources.shaders->getEntry(material.shader);
    const std::string icon = toUtf8(iconOf(AssetKind::kShader));
    const std::string shown = std::format("{}  {}", icon, entry != nullptr ? entry->path : "(none: pick one)");
    std::optional<std::string> picked;
    if (ImGui::BeginCombo("Shader", shown.c_str())) {
        if (ImGui::IsWindowAppearing()) {
            state.shaderChoices = findShaderChoices(state.assets);
        }
        bool engine = false;
        for (const std::string& choice : state.shaderChoices) {
            const bool isEngine = choice.starts_with(shader::kBuiltinShaderPrefix);
            if (isEngine != engine || &choice == &state.shaderChoices.front()) {
                ImGui::SeparatorText(isEngine ? "Engine" : "This game");
                engine = isEngine;
            }
            if (ImGui::Selectable(choice.c_str(), entry != nullptr && entry->path == choice)) {
                picked = choice;
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip("Pick a shader, or drop a .glsl file anywhere on this panel");
    }
    if (picked) {
        changeShader(state, resources, material, *picked);
    }
    if (entry != nullptr && !entry->error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(240, 110, 110, 255));
        ImGui::TextWrapped("%s", entry->error.c_str());  // NOLINT(cppcoreguidelines-pro-type-vararg)
        ImGui::PopStyleColor();
    }
}

/// @brief The list of the images of the game for the texture @p name, @p shown now.
/// @return The one picked, "" for none; nothing when none was.
std::optional<std::string> pickImage(EditorState& state, const std::string& name, const std::string& shown) {
    std::optional<std::string> picked;
    const std::string label =
        shown.empty() ? "(none)" : std::format("{}  {}", toUtf8(iconOf(AssetKind::kImage)), shown);
    if (ImGui::BeginCombo(name.c_str(), label.c_str())) {
        if (ImGui::IsWindowAppearing()) {
            state.imageChoices = findAssetChoices(state.assets, "texture");
        }
        if (ImGui::Selectable("(none)", shown.empty())) {
            picked = std::string{};
        }
        for (const std::string& choice : state.imageChoices) {
            if (ImGui::Selectable(choice.c_str(), choice == shown)) {
                picked = choice;
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip(shown.empty() ? "Pick an image, or drop one here" : shown);
    }
    return picked;
}

/// @brief The values and textures the shader declares, edited in place.
void drawValues(EditorState& state, const MaterialResources& resources, core::asset::AssetId id,
                const shader::Material& material, const cr::CompiledShader& compiled) {
    ImGui::SeparatorText("Values");
    if (compiled.materialValues.empty()) {
        gui::textDisabled("The shader declares no uniform.");
    }
    for (const cr::ShaderValue& declared : compiled.materialValues) {
        shader::MaterialValue value = currentValue(material, compiled, declared);
        if (editValue(declared.name, value)) {
            resources.materials->setValue(id, declared.name, value);
            state.markMaterialChanged(std::format("Edit '{}'", declared.name));
        }
    }
    if (!compiled.instanceValues.empty()) {
        std::string names;
        for (const cr::ShaderValue& declared : compiled.instanceValues) {
            names += std::format("{}{}", names.empty() ? "" : ", ", declared.name);
        }
        gui::textDisabled(std::format("Per entity (aylo.MaterialInstance): {}", names));
    }
    if (compiled.textures.empty()) {
        return;
    }
    ImGui::SeparatorText("Textures");
    for (const cr::ShaderTexture& declared : compiled.textures) {
        const auto set = std::ranges::find(material.textures, declared.name, &shader::Material::Texture::name);
        const plugins::graphics::TextureAssets::Entry* image =
            set != material.textures.end() ? resources.textures->get(set->texture) : nullptr;
        std::optional<std::string> picked = pickImage(state, declared.name, image != nullptr ? image->path : "");
        if (std::optional<std::string> dropped = droppedFile(AssetKind::kImage)) {
            picked = std::move(dropped);
        }
        if (!picked) {
            continue;
        }
        if (picked->empty()) {
            shader::Material cleared = material;
            std::erase_if(cleared.textures, [&](const auto& one) { return one.name == declared.name; });
            static_cast<void>(resources.materials->define(state.inspectedMaterial, std::move(cleared)));
        } else {
            resources.materials->setTexture(id, declared.name, resources.textures->load(*picked));
        }
        state.markMaterialChanged(std::format("Set the texture '{}'", declared.name));
    }
}
/// @return The name of the value @p index among @p names.
std::string nameAt(std::span<const std::string_view> names, std::size_t index) {
    return index < names.size() ? std::string{names.subspan(index, 1).front()} : std::string{};
}

/// @brief A combo of @p names whose first entry keeps the shader's @p inherited. @return Whether @p set changed.
template <typename Enum>
bool editRenderPart(const char* label, std::span<const std::string_view> names, Enum inherited,
                    std::optional<Enum>& set) {
    const std::string keep = std::format("shader's ({})", nameAt(names, static_cast<std::size_t>(inherited)));
    const std::string current = set ? nameAt(names, static_cast<std::size_t>(*set)) : keep;
    bool changed = false;
    if (ImGui::BeginCombo(label, current.c_str())) {
        if (ImGui::Selectable(keep.c_str(), !set)) {
            set.reset();
            changed = true;
        }
        for (std::size_t index = 0; index < names.size(); ++index) {
            const std::string name = nameAt(names, index);
            if (ImGui::Selectable(name.c_str(), set && static_cast<std::size_t>(*set) == index)) {
                set = static_cast<Enum>(index);
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

/// @brief A number of the render state, set or left to the shader's @p inherited. @return Whether @p set changed.
bool editRenderNumber(const char* label, float inherited, std::optional<float>& set) {
    bool overridden = set.has_value();
    bool changed = ImGui::Checkbox(std::format("##{}", label).c_str(), &overridden);
    if (changed) {
        set = overridden ? std::optional{inherited} : std::nullopt;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!overridden);
    float value = set.value_or(inherited);
    if (ImGui::DragFloat(label, &value, 0.1F) && set) {
        set = value;
        changed = true;
    }
    ImGui::EndDisabled();
    return changed;
}

/// @brief The render state of a 3D material (RenderStateOverride): each part the material's, or the shader's.
void drawRenderState(EditorState& state, const MaterialResources& resources, core::asset::AssetId id,
                     const shader::Material& material, const cr::CompiledShader& compiled) {
    if (compiled.findVariant(cr::ShaderTarget::kMesh) == nullptr) {
        return;
    }
    ImGui::SeparatorText("Render state");
    shader::RenderStateOverride edited = material.renderState;
    const cr::RenderState& inherited = compiled.renderState;
    bool changed = editRenderPart("Cull", shader::cullModeNames(), inherited.cull, edited.cull);
    changed = editRenderPart("Blend", shader::blendNames(), inherited.blend, edited.blend) || changed;
    changed = editRenderPart("Depth", shader::depthModeNames(), inherited.depth, edited.depth) || changed;
    changed = editRenderNumber("Depth bias", inherited.depthBias, edited.depthBias) || changed;
    changed = editRenderNumber("Depth bias slope", inherited.depthBiasSlope, edited.depthBiasSlope) || changed;
    if (changed) {
        resources.materials->setRenderState(id, edited);
        state.markMaterialChanged("Edit the render state");
    }
}
/// @brief The material drawn after this one on a model: a drop target for a `.material`, and a button to clear it.
void drawNextPass(EditorState& state, const MaterialResources& resources, core::asset::AssetId id,
                  const shader::Material& material, const cr::CompiledShader& compiled) {
    if (compiled.findVariant(cr::ShaderTarget::kMesh) == nullptr) {
        return;
    }
    const shader::MaterialAssets::Entry* next = resources.materials->getEntry(material.nextPass);
    ImGui::TextUnformatted("Next pass");
    ImGui::SameLine();
    ImGui::Button(std::format("{}  {}", toUtf8(iconOf(AssetKind::kMaterial)),
                              next != nullptr ? next->path : std::string{"(none: drop a .material here)"})
                      .c_str());
    if (const std::optional<std::string> dropped = droppedFile(AssetKind::kMaterial)) {
        const core::asset::AssetId nextId = core::asset::AssetId::fromPath(*dropped);
        try {
            if (resources.materials->get(nextId) == nullptr) {
                static_cast<void>(
                    shader::loadMaterialFile(*dropped, *resources.shaders, *resources.materials, *resources.textures));
            }
            if (nextId != id) {
                resources.materials->setNextPass(id, nextId);
                state.markMaterialChanged("Set the next pass");
            }
        } catch (const core::asset::exceptions::AssetLoadException& error) {
            state.refuse(error.what());
        }
    }
    if (next != nullptr) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear")) {
            resources.materials->setNextPass(id, core::asset::AssetId{});
            state.markMaterialChanged("Clear the next pass");
        }
    }
}
}  // namespace

void drawMaterialInspector(EditorState& state) {
    gui::textDisabled(std::format("{}  Material: {}", toUtf8(iconOf(AssetKind::kMaterial)), state.inspectedMaterial));
    const MaterialResources resources = resourcesOf(state);
    if (!resources.complete()) {
        ImGui::TextWrapped(  // NOLINT(cppcoreguidelines-pro-type-vararg): a constant format.
            "Your game has no materials yet: they come with the plugin aylo.Shader.");
        if (ImGui::Button("Add aylo.Shader")) {
            const std::vector<std::string> plugins{std::string{shader::ShaderPlugin::kName}};
            addPlugins(state, plugins, "a material", [path = state.inspectedMaterial](EditorState& next) {
                next.inspectAsset(path, AssetKind::kMaterial);
            });
        }
        return;
    }
    const std::optional<core::asset::AssetId> id = loadShown(state, resources);
    if (!id) {
        ImGui::TextWrapped("%s", state.materialError.c_str());  // NOLINT(cppcoreguidelines-pro-type-vararg)
        if (ImGui::Button("Read again")) {
            state.materialError.clear();
        }
        return;
    }
    const shader::Material material = *resources.materials->get(*id);  // a copy: editing replaces it
    drawShader(state, resources, material);
    if (const cr::CompiledShader* compiled = resources.shaders->get(material.shader)) {
        drawValues(state, resources, *id, material, *compiled);
        drawRenderState(state, resources, *id, material, *compiled);
        drawNextPass(state, resources, *id, material, *compiled);
    }
    ImGui::Separator();
    ImGui::BeginDisabled(!state.materialUnsaved);
    if (ImGui::Button(std::format("Save ({})", gui::shortcutText("S")).c_str())) {
        saveMaterial(state);
    }
    ImGui::EndDisabled();
    if (state.materialUnsaved) {
        ImGui::SameLine();
        gui::textDisabled("changed: every drawing using it shows it already");
    }
}

void dropOnMaterial(EditorState& state) {
    const MaterialResources resources = resourcesOf(state);
    const ImGuiPayload* held = ImGui::GetDragDropPayload();
    if (held == nullptr || !held->IsDataType(kAssetPayload) || !resources.complete() ||
        state.inspectedMaterial.empty()) {
        return;
    }
    const std::string path{static_cast<const char*>(held->Data), static_cast<std::size_t>(held->DataSize)};
    if (kindOf(path, false) != AssetKind::kShader) {
        return;  // the images and the materials have their own places in it
    }
    ImGuiWindow* const window = ImGui::GetCurrentWindow();
    if (!ImGui::BeginDragDropTargetCustom(window->InnerRect, window->GetID("##dropShader"))) {
        return;
    }
    const bool dropped = ImGui::AcceptDragDropPayload(kAssetPayload) != nullptr;
    ImGui::EndDragDropTarget();
    const core::asset::AssetId id = core::asset::AssetId::fromPath(state.inspectedMaterial);
    if (const shader::Material* material = resources.materials->get(id); dropped && material != nullptr) {
        changeShader(state, resources, shader::Material{*material}, path);
    }
}

void saveMaterial(EditorState& state) {
    const MaterialResources resources = resourcesOf(state);
    if (!resources.complete() || state.inspectedMaterial.empty() || state.assets.empty()) {
        return;
    }
    try {
        const shader::MaterialFile file =
            shader::describeMaterial(core::asset::AssetId::fromPath(state.inspectedMaterial), *resources.shaders,
                                     *resources.materials, *resources.textures);
        std::ofstream out{state.assets / state.inspectedMaterial, std::ios::binary | std::ios::trunc};
        out << file.write();
        if (!out) {
            state.refuse(std::format("Could not write {}", state.inspectedMaterial));
            return;
        }
    } catch (const core::asset::exceptions::AssetLoadException& error) {
        state.refuse(error.what());
        return;
    }
    state.materialUnsaved = false;
    state.status = std::format("Saved {}", state.inspectedMaterial);
}

}  // namespace aylo::editor::panels
