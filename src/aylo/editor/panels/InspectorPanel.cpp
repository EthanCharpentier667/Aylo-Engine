/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** InspectorPanel
*/

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "AssetKind.hpp"
#include "FieldEditor.hpp"
#include "Panels.hpp"
#include "SceneActions.hpp"
#include "WorldView.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/component/ComponentRegistry.hpp"
#include "aylo/ecs/component/Components.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/hierarchy/Disabled.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/type/TypeTraits.hpp"
#include "aylo/ecs/world/World.hpp"
#include "editor/EditorState.hpp"
#include "editor/behaviour/BehaviourFiles.hpp"
#include "editor/gui/Text.hpp"
#include "editor/scene/ColliderOutline.hpp"
#include "editor/scene/Instance.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "editor/shell/TextEditor.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/ComponentValues.hpp"

namespace aylo::editor::panels {

namespace {
namespace capsule = plugins::capsule;

/// @brief Shows a line of text.
void line(const std::string& text) { ImGui::TextUnformatted(text.c_str()); }

/// @brief Fills the shared text field with @p text, cut to its size.
void fillTextField(EditorState& state, std::string_view text) {
    state.textField.fill('\0');
    std::memcpy(state.textField.data(), text.data(), std::min(text.size(), state.textField.size() - 1));
}

/// @return Whether the Inspector shows the component @p name: neither one the editor hides nor a Behaviour's tag.
bool isShown(const EditorState& state, const std::string& name, bool inScene) {
    return !isHiddenComponent(name, inScene) &&
           !behaviour::isBehaviourTag(state.world->getComponents().getRegistry(), name);
}

/// @brief Opens the file of `scripts/behaviours/` that declares the Behaviour @p name in the text editor, or says why
/// it cannot on the status line.
void openBehaviourScript(EditorState& state, const std::string& name) {
    const auto file = behaviour::findBehaviourFile(behaviour::behavioursFolder(state.assets), name);
    if (!file) {
        state.refuse(std::format("No file of scripts/behaviours/ declares '{}'", name));
    } else if (!shell::openInTextEditor(state.textEditor, *file)) {
        state.refuse(std::format("Could not run '{}'", state.textEditor));
    }
}

/// @brief The "Add component" button and its list of the components @p has says are missing, the Behaviours under
/// their own heading.
/// @return The component picked, if any.
template <typename Has>
std::optional<ecs::ComponentId> pickComponent(EditorState& state, bool inScene, const Has& has) {
    std::optional<ecs::ComponentId> picked;
    if (ImGui::Button("Add component", ImVec2{-FLT_MIN, 0.0F})) {
        state.componentFilter.fill('\0');
        ImGui::OpenPopup("##addComponent");
    }
    if (!ImGui::BeginPopup("##addComponent")) {
        return picked;
    }
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetKeyboardFocusHere();  // type at once
    }
    ImGui::InputTextWithHint("##componentFilter", "Search", state.componentFilter.data(), state.componentFilter.size());
    const std::string wanted{state.componentFilter.data()};
    const ecs::ComponentRegistry& registry = state.world->getComponents().getRegistry();
    std::vector<const ecs::ComponentInfo*> behaviours;
    const auto offer = [&picked](const ecs::ComponentInfo& info) {
        if (ImGui::Selectable(info.type.name.c_str())) {
            picked = info.type.id;
            ImGui::CloseCurrentPopup();
        }
    };
    for (std::size_t index = 0; index < registry.getCount(); ++index) {
        const auto id = static_cast<ecs::ComponentId>(index);
        const ecs::ComponentInfo* info = registry.findById(id);
        if (info == nullptr || has(id) || !isShown(state, info->type.name, inScene) ||
            !gui::containsIgnoringCase(info->type.name, wanted)) {
            continue;
        }
        if (behaviour::isBehaviour(*state.app, info->type.name)) {
            behaviours.push_back(info);
        } else {
            offer(*info);
        }
    }
    if (!behaviours.empty()) {
        ImGui::SeparatorText("Behaviours");
        for (const ecs::ComponentInfo* info : behaviours) {
            offer(*info);
        }
    }
    ImGui::EndPopup();
    return picked;
}

/// @brief A component's header: what it says and offers besides its name.
struct HeaderLook {
    bool removable{true};   ///< Whether it has the button that removes the component.
    bool editable{true};    ///< Whether it has a menu.
    std::string_view note;  ///< What follows its name, in the colour of a change; empty: nothing does.
    std::string capsule;    ///< The capsule its menu applies the component to, or reverts it to; empty: neither.
    std::string refused;    ///< Why it cannot be applied; empty: it can.
};

/// @brief What the user asked of a component by its header.
enum class HeaderAsk : std::uint8_t {
    kNone,    ///< Nothing.
    kRemove,  ///< To remove it.
    kApply,   ///< To give its value to the capsule the node instances.
    kRevert,  ///< To take back the value of that capsule.
    kReset,   ///< To give it the values it had when it was added.
};

/// @brief The entries that give a component to the capsule of an instance, or take that capsule's back.
void applyItems(const HeaderLook& look, HeaderAsk& ask) {
    if (ImGui::MenuItem(std::format("Apply to {}", look.capsule).c_str(), nullptr, false, look.refused.empty())) {
        ask = HeaderAsk::kApply;
    }
    if (!look.refused.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        gui::tooltip(look.refused);
    }
    if (ImGui::MenuItem(std::format("Revert to {}", look.capsule).c_str())) {
        ask = HeaderAsk::kRevert;
    }
}

/// @brief Shows a component's header, with a button that removes it and a menu: it resets the component, a Behaviour's
/// opens its script, the one of a component an instance changes applies or reverts it.
/// @return Whether its fields are shown; @p ask is what the user asked of it.
bool componentHeader(EditorState& state, const ecs::ComponentInfo& info, const HeaderLook& look, HeaderAsk& ask) {
    bool kept = true;
    const std::string title = std::format("{}{}{}###component{}", shortName(info.type.name),
                                          look.note.empty() ? "" : "  ", look.note, info.type.id);
    if (!look.note.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram));
    }
    const bool open =
        ImGui::CollapsingHeader(title.c_str(), look.removable ? &kept : nullptr, ImGuiTreeNodeFlags_DefaultOpen);
    if (!look.note.empty()) {
        ImGui::PopStyleColor();
    }
    const bool isBehaviour = behaviour::isBehaviour(*state.app, info.type.name);
    if (ImGui::IsItemHovered()) {
        gui::tooltip(isBehaviour ? std::format("{} (Behaviour: right-click to open its script)", info.type.name)
                                 : info.type.name);
    }
    if (look.editable && ImGui::BeginPopupContextItem()) {
        if (ImGui::MenuItem("Reset")) {
            ask = HeaderAsk::kReset;
        }
        if (ImGui::IsItemHovered()) {
            gui::tooltip("Back to the values it has when it is added. Right-click a field to reset it alone");
        }
        if (isBehaviour && ImGui::MenuItem("Open script")) {
            openBehaviourScript(state, info.type.name);
        }
        if (!look.capsule.empty()) {
            ImGui::Separator();
            applyItems(look, ask);
        }
        ImGui::EndPopup();
    }
    if (!kept) {
        ask = HeaderAsk::kRemove;
    }
    if (open && kept && scene::isCollider(info.type.name)) {
        ImGui::Checkbox("Show in the Scene", &state.showColliders);
        if (ImGui::IsItemHovered()) {
            gui::tooltip("Outlines the colliders of what is selected, in the Scene panel and the Actor tabs");
        }
    }
    return open && kept;
}

/// @brief Shows the name and the side of node @p index of @p edited, which is not the root.
/// @return Whether the user changed them.
bool editNameAndSide(EditorState& state, capsule::Capsule& edited, std::uint32_t index) {
    bool changed = false;
    const capsule::CapsuleNode& node = edited.editNode(index);
    // Filled from the node unless it is being typed in, so the user's typing stays until Enter.
    if (ImGui::GetActiveID() != ImGui::GetID("Name")) {
        fillTextField(state, node.name);
    }
    if (ImGui::InputText("Name", state.textField.data(), state.textField.size(),
                         ImGuiInputTextFlags_EnterReturnsTrue)) {
        if (scene::renameNode(edited, index, state.textField.data())) {
            changed = true;
        } else {
            state.refuse(std::format("'{}' cannot name this node: a sibling has it, or it is empty or has a '/'",
                                     state.textField.data()));
        }
    }
    static constexpr std::array<const char*, 3> kSides{"server", "client", "both"};
    static constexpr std::array<ecs::Side, 3> kSideValues{ecs::Side::kServer, ecs::Side::kClient, ecs::Side::kBoth};
    int side = 0;
    for (std::size_t choice = 0; choice < kSideValues.size(); ++choice) {
        if (edited.editNode(index).side == kSideValues.at(choice)) {
            side = static_cast<int>(choice);
        }
    }
    if (ImGui::Combo("Side", &side, kSides.data(), static_cast<int>(kSides.size()))) {
        edited.editNode(index).side = kSideValues.at(static_cast<std::size_t>(side));
        changed = true;
    }
    return changed;
}

/// @brief Shows the "Active" box of something that `Disabled` switches off: ticked while it does not have it.
/// @param active Whether it is active now.
/// @return The new state when the user clicked the box, or nothing.
std::optional<bool> editActive(const bool active) {
    bool ticked = active;
    if (ImGui::Checkbox("Active", &ticked)) {
        return ticked;
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip(
            "Unticked, it has aylo.Disabled: the drawing, physics, audio and script systems skip it and its "
            "children");
    }
    return std::nullopt;
}

/// @brief What the user asked for the capsule a node instances: done once the node is drawn, since it replaces it.
struct InstanceAsk {
    HeaderAsk ask{HeaderAsk::kNone};           ///< To apply, or to revert.
    std::vector<ecs::ComponentId> components;  ///< What.
};

/// @brief Says what an instance is and what it changes of its capsule, with the buttons that apply or revert it all.
/// @param path The path of its capsule.
void drawInstance(EditorState& state, const capsule::Capsules& capsules, const capsule::CapsuleNode& node,
                  const std::string& path, InstanceAsk& asked) {
    line(std::format("Instance of {}", path));
    ImGui::SameLine();
    if (ImGui::SmallButton("Open")) {
        asked = {.ask = HeaderAsk::kNone, .components = {}};
        state.openNext = path;
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip(std::format("Edit {}: every instance of it follows", path));
    }
    std::vector<ecs::ComponentId> changes = scene::changesOf(capsules, node);
    if (changes.empty()) {
        ImGui::PushTextWrapPos();
        gui::textDisabled("As its capsule. What you change here stays here.");
        ImGui::PopTextWrapPos();
        return;
    }
    line(std::format("{} component{} changed here.", changes.size(), changes.size() == 1 ? "" : "s"));
    if (ImGui::Button("Apply to the capsule")) {
        asked = {.ask = HeaderAsk::kApply, .components = changes};
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip(std::format("Writes these changes in {}: every instance of it gets them", path));
    }
    ImGui::SameLine();
    if (ImGui::Button("Revert")) {
        asked = {.ask = HeaderAsk::kRevert, .components = std::move(changes)};
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip("Back to what the capsule has");
    }
}

/// @return The components the Inspector shows for @p node: what its capsule gives it, then its own.
std::vector<ecs::ComponentId> componentsOf(const capsule::Capsules& capsules, const capsule::CapsuleNode& node) {
    std::vector<ecs::ComponentId> ids = scene::inheritedComponents(capsules, node);
    for (std::size_t value = 0; value < node.values.getCount(); ++value) {
        if (std::ranges::find(ids, node.values.getId(value)) == ids.end()) {
            ids.push_back(node.values.getId(value));
        }
    }
    return ids;
}

/// @return The path of the capsule @p node instances, and which is there; "": none.
std::string sourceOf(const capsule::Capsules& capsules, const capsule::CapsuleNode& node) {
    return node.instance && scene::instancedBy(capsules, node) != nullptr ? node.instance->path : std::string{};
}

/// @return The value of component @p id of @p node: its own, else the one @p inherited from its capsule.
std::span<const std::byte> valueOf(const capsule::CapsuleNode& node, ecs::ComponentId id,
                                   std::optional<std::span<const std::byte>> inherited) {
    return node.values.has(id) ? node.values.get(id) : inherited.value_or(std::span<const std::byte>{});
}

/// @return What the header of component @p id of node @p index says and offers.
/// @param inherited Whether its capsule gives the node this component.
HeaderLook lookOf(const capsule::Capsules& capsules, capsule::Capsule& edited, std::uint32_t index, ecs::ComponentId id,
                  std::string_view name, bool inherited) {
    const capsule::CapsuleNode& node = edited.editNode(index);
    HeaderLook look{.removable = !inherited};
    const std::string source = sourceOf(capsules, node);
    if (!source.empty() && node.values.has(id) && !scene::isPlacement(name)) {
        look.note = inherited ? "(changed)" : "(added)";
        look.capsule = source;
        look.refused = scene::whyNotApplied(edited, node, id).value_or("");
    }
    return look;
}

/// @brief Shows the components of node @p index of @p edited, changed and removed in place; those an instance gets from
/// its capsule too, and a change of one is the node's own.
/// @return Whether the user changed them.
bool editNodeComponents(EditorState& state, const capsule::Capsules& capsules, capsule::Capsule& edited,
                        std::uint32_t index, InstanceAsk& asked) {
    const ecs::Components& components = state.world->getComponents();
    bool changed = false;
    // The ids first: changing a value while walking the values would move them.
    for (const ecs::ComponentId id : componentsOf(capsules, edited.editNode(index))) {
        const ecs::ComponentInfo* info = components.getRegistry().findById(id);
        if (info == nullptr || !isShown(state, info->type.name, true)) {
            continue;
        }
        capsule::ComponentValues& values = edited.editNode(index).values;
        const auto inherited = scene::inheritedValue(capsules, edited.editNode(index), id);
        HeaderAsk ask = HeaderAsk::kNone;
        if (componentHeader(state, *info, lookOf(capsules, edited, index, id, info->type.name, inherited.has_value()),
                            ask)) {
            ValueCopy copy{info->type, valueOf(edited.editNode(index), id, inherited)};
            ImGui::PushID(static_cast<int>(id));
            const DefaultValue added{info->type};
            const std::span<const std::byte> base = inherited.value_or(added.getBytes());
            if (editFields(*state.world, info->type, copy.getBytes(), &edited, base, &state.boneSearch)) {
                values.set(components, id, copy.getBytes());
                changed = true;
            }
            ImGui::PopID();
        }
        if (ask == HeaderAsk::kRemove) {
            static_cast<void>(values.remove(id));
            changed = true;
        } else if (ask == HeaderAsk::kReset) {
            const DefaultValue added{info->type};
            values.set(components, id, added.getBytes());
            changed = true;
        } else if (ask != HeaderAsk::kNone) {
            asked = {.ask = ask, .components = {id}};
        }
    }
    return changed;
}

/// @brief Shows the "Active" box of a node of a capsule the scene instances, and, once it is changed, the buttons that
/// apply it to that capsule or drop it.
/// @param shown The node.
/// @return What to apply (setActiveInCapsule()), once the nodes are drawn: it replaces the capsule.
std::optional<ActiveChange> editActiveInCapsule(EditorState& state, const capsule::Capsules& capsules,
                                                const scene::InnerNode& shown, ecs::ComponentId disabled) {
    const std::optional<scene::InnerNode> off = scene::findDisabled(capsules, shown, disabled);
    const scene::InnerNode where = off.value_or(shown);
    std::optional<ActiveChange>& change = state.activeChange;
    if (change && (change->capsule != where.capsule->getId() || change->node != where.node ||
                   change->active != off.has_value())) {
        change.reset();  // of another node, or done since
    }
    if (const auto active = editActive(off.has_value() == change.has_value())) {
        change.reset();
        if (*active == off.has_value()) {
            change = ActiveChange{.capsule = where.capsule->getId(), .node = where.node, .active = *active};
        }
    }
    if (!change) {
        return std::nullopt;
    }
    const std::string path{where.capsule->getPath()};
    ImGui::SameLine();
    gui::textDisabled("(changed)");
    std::optional<ActiveChange> asked;
    if (ImGui::Button("Apply to the capsule")) {
        asked = change;
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip(std::format("Writes it in {}: every instance of it gets it", path));
    }
    ImGui::SameLine();
    if (ImGui::Button("Revert")) {
        change.reset();
    }
    ImGui::PushTextWrapPos();
    gui::textDisabled(std::format("Nothing changes until you apply it: only {} can switch this on or off.", path));
    ImGui::PopTextWrapPos();
    return asked;
}

/// @brief What the "Active" box of a node of the scene did.
struct ActiveEdit {
    bool changed{false};                ///< The node changed.
    std::optional<ActiveChange> asked;  ///< What to apply to a capsule it instances, once the node is drawn.
};

/// @brief Shows the "Active" box of node @p index of @p edited. One its capsule switches off is switched on there; one
/// an instance switches off has a button that gives it to its capsule.
/// @param asked What the user asked for the capsule of an instance.
ActiveEdit editNodeActive(EditorState& state, const capsule::Capsules& capsules, capsule::Capsule& edited,
                          std::uint32_t index, InstanceAsk& asked) {
    const ecs::Components& components = state.world->getComponents();
    const auto disabled = components.find(ecs::TypeTraits<ecs::Disabled>::kName);
    if (!disabled) {
        return {};
    }
    capsule::CapsuleNode& node = edited.editNode(index);
    const scene::InnerNode source{.capsule = scene::instancedBy(capsules, node), .node = 0};
    const std::optional<scene::InnerNode> off = scene::findDisabled(capsules, source, *disabled);
    if (off && !node.values.has(*disabled)) {
        return {.asked = editActiveInCapsule(state, capsules, source, *disabled)};
    }
    const auto active = editActive(!node.values.has(*disabled));
    if (source.capsule != nullptr && node.values.has(*disabled) && !off) {
        ImGui::SameLine();
        gui::textDisabled("(changed)");
        ImGui::SameLine();
        if (ImGui::SmallButton("Apply")) {
            asked = {.ask = HeaderAsk::kApply, .components = {*disabled}};
        }
        if (ImGui::IsItemHovered()) {
            gui::tooltip(
                std::format("Switches it off in {}: in every instance of it", std::string{source.capsule->getPath()}));
        }
    }
    if (!active) {
        return {};
    }
    if (*active) {
        static_cast<void>(node.values.remove(*disabled));
        if (off) {  // its capsule switches it off too
            state.activeChange = ActiveChange{.capsule = off->capsule->getId(), .node = off->node, .active = true};
        }
    } else {
        node.values.set(components, *disabled, {});
    }
    return {.changed = true};
}

/// @brief Shows the node inside an instance that the Hierarchy selected, as its capsule has it: read-only but for its
/// "Active" box, with the button that opens the capsule.
void drawInner(EditorState& state, const capsule::Capsules& capsules, const scene::InnerNode& inner) {
    const capsule::CapsuleNode& node = *std::next(inner.capsule->getNodes().begin(), inner.node);
    const std::string path{inner.capsule->getPath()};
    line(std::format("Node: {}", inner.capsule->getNodePath(inner.node)));
    line(std::format("In {}", path));
    ImGui::PushTextWrapPos();
    gui::textDisabled("It belongs to that capsule: open it to change this node, in every instance.");
    ImGui::PopTextWrapPos();
    if (ImGui::Button("Open the capsule", ImVec2{-FLT_MIN, 0.0F})) {
        state.openNext = path;
        state.openNextNode = inner.node;
    }
    std::optional<ActiveChange> asked;
    if (const auto disabled = state.world->getComponents().find(ecs::TypeTraits<ecs::Disabled>::kName)) {
        asked = editActiveInCapsule(state, capsules, inner, *disabled);
    }
    ImGui::Separator();
    for (const ecs::ComponentId id : componentsOf(capsules, node)) {
        const ecs::ComponentInfo* info = state.world->getComponents().getRegistry().findById(id);
        if (info == nullptr || !isShown(state, info->type.name, true)) {
            continue;
        }
        HeaderAsk ask = HeaderAsk::kNone;
        if (componentHeader(state, *info, {.removable = false, .editable = false}, ask)) {
            ValueCopy copy{info->type, valueOf(node, id, scene::inheritedValue(capsules, node, id))};
            ImGui::PushID(static_cast<int>(id));
            ImGui::BeginDisabled();
            static_cast<void>(
                editFields(*state.world, info->type, copy.getBytes(), inner.capsule, {}, &state.boneSearch));
            ImGui::EndDisabled();
            ImGui::PopID();
        }
    }
    if (asked) {  // last: it replaces the capsule
        setActiveInCapsule(state, asked->capsule, asked->node, asked->active);
    }
}

/// @return The node inside node @p index of @p edited that the Hierarchy selected; nothing: the node itself is.
std::optional<scene::InnerNode> shownInner(const EditorState& state, const capsule::Capsules& capsules,
                                           const capsule::Capsule& edited, std::uint32_t index) {
    const auto& inner = state.selectedInner;
    if (!inner || inner->capsule != edited.getId() || inner->instance != index) {
        return std::nullopt;
    }
    return scene::findInner(capsules, *std::next(edited.getNodes().begin(), index), inner->path);
}

/// @brief Shows node @p index of the capsule being edited, @p id: its name, side, instance and components, and applies
/// what the user changes.
void drawNode(EditorState& state, capsule::CapsuleId id, std::uint32_t index) {
    auto capsules = state.world->getResources().getMut<capsule::Capsules>();
    if (!capsules || capsules->find(id) == nullptr) {
        ImGui::TextUnformatted("The capsule is not loaded.");
        return;
    }
    capsule::Capsule& edited = capsules->edit(id);
    if (index >= edited.getNodes().size()) {
        state.selectedNode = 0;
        return;
    }
    if (const auto inner = shownInner(state, *capsules, edited, index)) {
        drawInner(state, *capsules, *inner);
        return;
    }
    const ecs::Components& components = state.world->getComponents();
    line(std::format("Node: {}", index == 0 ? std::string{edited.getPath()} : edited.getNodePath(index)));
    // Named before a rename changes it: the step says which node it was.
    const std::string shown =
        index == 0 ? std::filesystem::path{edited.getPath()}.stem().string() : edited.editNode(index).name;
    std::string label = std::format("Edit '{}'", shown);
    bool changed = index != 0 && editNameAndSide(state, edited, index);
    InstanceAsk asked;
    if (const capsule::CapsuleNode& node = edited.editNode(index); node.instance) {
        drawInstance(state, *capsules, node, node.instance->path, asked);
    }
    const ActiveEdit active = editNodeActive(state, *capsules, edited, index, asked);
    changed = active.changed || changed;
    ImGui::Separator();
    changed = editNodeComponents(state, *capsules, edited, index, asked) || changed;
    ImGui::Separator();
    capsule::ComponentValues& values = edited.editNode(index).values;
    if (const auto picked = pickComponent(state, true, [&](ecs::ComponentId value) {
            return values.has(value) || scene::inheritedValue(*capsules, edited.editNode(index), value).has_value();
        })) {
        const DefaultValue added{components.getRegistry().findById(*picked)->type};
        values.set(components, *picked, added.getBytes());
        label = std::format("Add a component to '{}'", shown);
        changed = true;
    }
    if (changed) {
        scene::respawn(*state.world, id);
        state.markEditedUnsaved(label);
    }
    // Last: these replace the capsule edited.
    if (asked.ask == HeaderAsk::kApply) {
        applyToCapsule(state, index, asked.components);
    } else if (asked.ask == HeaderAsk::kRevert) {
        revertToCapsule(state, index, asked.components);
    } else if (active.asked) {
        setActiveInCapsule(state, active.asked->capsule, active.asked->node, active.asked->active);
    }
}

/// @brief Shows @p entity of the running world: its components, changed in place, added and removed. What is
/// changed here is lost at Stop.
void drawEntity(EditorState& state, const ecs::Entity entity) {
    ecs::World& world = *state.world;
    line(std::format("Entity #{} (generation {})", entity.getIndex(), entity.getGeneration()));
    gui::textDisabled("Changes while playing are lost at Stop.");
    ecs::Components& components = world.getComponents();
    if (const auto disabled = components.find(ecs::TypeTraits<ecs::Disabled>::kName)) {
        if (const auto active = editActive(!components.has(entity, *disabled))) {
            if (*active) {
                static_cast<void>(components.remove(entity, *disabled));
            } else {
                static_cast<void>(components.add(entity, *disabled, {}));
            }
        }
    }
    ImGui::Separator();
    const std::size_t count = components.getRegistry().getCount();
    std::optional<ecs::ComponentId> removed;
    for (std::size_t index = 0; index < count; ++index) {
        const auto id = static_cast<ecs::ComponentId>(index);
        const ecs::ComponentInfo* info = components.getRegistry().findById(id);
        if (info == nullptr || !components.has(entity, id) || !isShown(state, info->type.name, false)) {
            continue;
        }
        HeaderAsk ask = HeaderAsk::kNone;
        if (componentHeader(state, *info, {}, ask)) {
            ValueCopy copy{info->type, components.get(entity, id)};
            ImGui::PushID(static_cast<int>(index));
            const DefaultValue added{info->type};
            if (editFields(world, info->type, copy.getBytes(), nullptr, added.getBytes(), &state.boneSearch)) {
                // Written back through the access that marks it changed.
                assignValue(info->type, components.getMut(entity, id), copy.getBytes());
            }
            ImGui::PopID();
        }
        if (ask == HeaderAsk::kReset) {
            const DefaultValue added{info->type};
            assignValue(info->type, components.getMut(entity, id), added.getBytes());
        }
        if (ask == HeaderAsk::kRemove) {
            removed = id;
        }
    }
    if (removed) {
        static_cast<void>(components.remove(entity, *removed));
    }
    ImGui::Separator();
    if (const auto picked =
            pickComponent(state, false, [&](ecs::ComponentId id) { return components.has(entity, id); })) {
        const DefaultValue added{components.getRegistry().findById(*picked)->type};
        static_cast<void>(components.add(entity, *picked, added.getBytes()));
    }
}

/// @return The node the Inspector is locked on, when it is of another capsule than the one edited; null: it is not.
const LockedNode* lockedElsewhere(const EditorState& state) {
    const auto* node = state.inspectorLock ? std::get_if<LockedNode>(&*state.inspectorLock) : nullptr;
    return node != nullptr && !state.play.isPlaying() && state.getEdited() != node->capsule ? node : nullptr;
}

/// @return Whether what the Inspector is locked on is no longer there to show: Play and Stop change what there is.
bool isLockStale(const EditorState& state) {
    if (!state.inspectorLock) {
        return false;
    }
    if (std::holds_alternative<LockedNode>(*state.inspectorLock)) {
        return state.play.isPlaying();
    }
    if (std::holds_alternative<ecs::Entity>(*state.inspectorLock)) {
        return !state.play.isPlaying();
    }
    return state.inspectedAsset.empty();
}

/// @brief The padlock at the right of the first line: closed, the Inspector keeps showing the same thing while others
/// are selected, so they can be dragged onto its fields.
void drawLock(EditorState& state) {
    if (isLockStale(state)) {
        state.unlockInspector();
    }
    const bool locked = state.inspectorLock.has_value();
    const std::string icon = toUtf8(locked ? U'\uf023' : U'\uf09c');
    const ImVec2 start = ImGui::GetCursorPos();
    const float width = ImGui::CalcTextSize(icon.c_str()).x + (ImGui::GetStyle().FramePadding.x * 2.0F);
    ImGui::SetCursorPosX(start.x + std::max(ImGui::GetContentRegionAvail().x - width, 0.0F));
    if (locked) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    }
    if (ImGui::SmallButton(std::format("{}###lock", icon).c_str())) {
        if (locked) {
            state.unlockInspector();
        } else {
            state.lockInspector();
        }
    }
    if (locked) {
        ImGui::PopStyleColor();
    }
    if (ImGui::IsItemHovered()) {
        gui::tooltip(locked ? "Locked: click to follow the selection again"
                            : "Lock: keep showing this while you select something else");
    }
    ImGui::SetCursorPos(start);  // the first line of what is shown is beside it
}

/// @brief Says which node the Inspector is locked on, when its capsule is not the one edited.
void drawAway(const EditorState& state, const LockedNode& away) {
    const auto* capsules = state.world->getResources().get<capsule::Capsules>();
    const capsule::Capsule* owner = capsules != nullptr ? capsules->find(away.capsule) : nullptr;
    ImGui::PushTextWrapPos();
    ImGui::TextUnformatted(std::format("Locked on '{}' of {}, which is not the one being edited.", away.path,
                                       owner != nullptr ? owner->getPath() : std::string_view{"a capsule"})
                               .c_str());
    ImGui::PopTextWrapPos();
}

/// @brief Shows what is inspected: an asset, a node of the capsule edited, or an entity.
void drawInspected(EditorState& state) {
    const std::optional<plugins::capsule::CapsuleId> edited = state.getEdited();
    const std::optional<std::uint32_t> node = state.resolveInspectedNode();
    const auto* locked = state.inspectorLock ? std::get_if<ecs::Entity>(&*state.inspectorLock) : nullptr;
    const ecs::Entity entity = locked != nullptr ? *locked : state.selected;
    if (!state.inspectedAsset.empty()) {
        drawAssetInspector(state);
        dropOnMaterial(state);
    } else if (!state.play.isPlaying() && edited && node) {
        drawNode(state, *edited, *node);
    } else if (const LockedNode* away = lockedElsewhere(state); away != nullptr) {
        drawAway(state, *away);
    } else if (!entity.isNull() && state.world->isAlive(entity)) {
        // Online, the world is the server's copy: a client never writes it. Edit it from the Server panel.
        const bool online = state.session->online.isActive();
        if (online) {
            gui::textDisabled("Online: read-only. Edit the server's world in the Server panel.");
        }
        ImGui::BeginDisabled(online);
        drawEntity(state, entity);
        ImGui::EndDisabled();
    } else {
        ImGui::PushTextWrapPos();
        ImGui::TextUnformatted(edited ? "Select a node."
                                      : "Open a scene or an actor in the Assets, or select an entity.");
        ImGui::PopTextWrapPos();
    }
}
}  // namespace

void drawInspectorPanel(EditorState& state) {
    if (!state.showInspector) {
        return;
    }
    if (ImGui::Begin("Inspector", &state.showInspector)) {
        drawLock(state);
        drawInspected(state);
    }
    ImGui::End();
    if (!state.openNext.empty()) {  // once nothing of the capsule edited is being drawn
        openPrefab(state, std::exchange(state.openNext, {}));
        if (const auto node = std::exchange(state.openNextNode, std::nullopt)) {
            state.selectNodes(std::array{*node});
        }
    }
}

}  // namespace aylo::editor::panels
