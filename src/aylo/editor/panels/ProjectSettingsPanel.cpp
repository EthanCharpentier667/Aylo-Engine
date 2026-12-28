/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** ProjectSettingsPanel
*/

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Panels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/app/Plugin.hpp"
#include "aylo/ecs/app/PluginRegistry.hpp"
#include "core/layout/Layout.hpp"
#include "editor/EditorState.hpp"
#include "editor/gui/Text.hpp"
#include "editor/gui/Theme.hpp"
#include "editor/panels/AssetChoices.hpp"
#include "editor/panels/PluginInfo.hpp"
#include "editor/project/ProjectPanelState.hpp"
#include "editor/project/ProjectText.hpp"
#include "editor/project/SettingsCatalog.hpp"
#include "editor/shell/TextEditor.hpp"

namespace aylo::editor::panels {
namespace {
using project::ProjectPanelState;
using project::SettingInfo;
using project::SettingKind;
using project::SettingsPage;
using project::ValueSource;
using project::ValueText;

constexpr ImVec2 kFirstSize{820.0F, 560.0F};  ///< Of the window, the first time.
constexpr float kPagesWidth = 130.0F;         ///< Of the list of pages.
constexpr float kLabelWidth = 170.0F;         ///< Of the names of the settings.
constexpr std::size_t kTextSize = 256;        ///< The longest text typed for a setting.
constexpr std::array kPages{SettingsPage::kPlugins, SettingsPage::kGame,  SettingsPage::kWindow, SettingsPage::kNetwork,
                            SettingsPage::kPhysics, SettingsPage::kAudio, SettingsPage::kEditor};

/// @brief Shows @p text greyed out, wrapped at the edge of the window.
void hint(const std::string& text) {
    ImGui::PushTextWrapPos(0.0F);
    gui::textDisabled(text);
    ImGui::PopTextWrapPos();
}

/// @brief Shows @p text in @p tone, wrapped at the edge of the window.
void wrappedTone(const std::string& text, gui::Tone tone) {
    ImGui::PushTextWrapPos(0.0F);
    gui::textTone(text, tone);
    ImGui::PopTextWrapPos();
}

/// @brief A field for @p text.
/// @return The text once typed in; nothing while it is the same.
std::optional<std::string> textField(const char* id, const std::string& text, const char* empty) {
    std::array<char, kTextSize> buffer{};
    std::ranges::copy(text.substr(0, buffer.size() - 1), buffer.begin());
    if (!ImGui::InputTextWithHint(id, empty, buffer.data(), buffer.size())) {
        return std::nullopt;
    }
    return std::string{buffer.data()};
}

/// @return The first number of the literal @p value, or 0.
double numberOf(std::string_view value) { return project::readNumber(value).value_or(0.0); }

/// @return @p value in the bounds of @p setting, if it has some.
double clampTo(const SettingInfo& setting, double value) {
    return setting.least < setting.most ? std::clamp(value, setting.least, setting.most) : value;
}

/// @return @p numbers as a list of Luau.
std::string listOf(const std::vector<double>& numbers) {
    std::string list;
    for (const double number : numbers) {
        list += std::format("{}{}", list.empty() ? "" : ", ", project::toLiteral(number));
    }
    return std::format("{{ {} }}", list);
}

/// @brief The numbers of a list, side by side.
/// @return The list once one changed.
std::optional<std::string> editNumbers(const SettingInfo& setting, std::string_view value) {
    std::vector<double> numbers = project::readNumbers(value).value_or(std::vector<double>{});
    numbers.resize(project::readNumbers(setting.fallback).value_or(numbers).size());
    const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
    const auto count = static_cast<float>(numbers.size());
    const float width = (ImGui::GetContentRegionAvail().x - (gap * (count - 1.0F))) / count;
    bool changed = false;
    for (std::size_t index = 0; index < numbers.size(); ++index) {
        if (index > 0) {
            ImGui::SameLine(0.0F, gap);
        }
        ImGui::PushID(static_cast<int>(index));
        ImGui::SetNextItemWidth(width);
        double& number = numbers.at(index);
        if (ImGui::InputDouble("##number", &number, 0.0, 0.0, "%g")) {
            number = clampTo(setting, number);
            changed = true;
        }
        ImGui::PopID();
    }
    return changed ? std::optional{listOf(numbers)} : std::nullopt;
}

/// @brief A color, from 0 to 1. A fourth number, how opaque it is, stays.
std::optional<std::string> editColor(std::string_view value) {
    std::vector<double> numbers = project::readNumbers(value).value_or(std::vector<double>{});
    numbers.resize(std::max<std::size_t>(numbers.size(), 3));
    std::array<float, 3> color{};
    std::ranges::transform(numbers.begin(), numbers.begin() + 3, color.begin(),
                           [](double channel) { return static_cast<float>(channel); });
    if (!ImGui::ColorEdit3("##color", color.data(), ImGuiColorEditFlags_Float)) {
        return std::nullopt;
    }
    constexpr double kSteps = 1000.0;  // three decimals: what a person would write
    std::ranges::transform(color, numbers.begin(),
                           [](float channel) { return std::round(static_cast<double>(channel) * kSteps) / kSteps; });
    return listOf(numbers);
}

/// @brief The scenes of the assets, in a list.
std::optional<std::string> editScene(const EditorState& state, ProjectPanelState& panel, const std::string& scene) {
    std::optional<std::string> chosen;
    if (ImGui::BeginCombo("##scene", scene.empty() ? "None" : scene.c_str())) {
        if (ImGui::IsWindowAppearing()) {
            panel.scenes = findScenes(state.assets);
        }
        for (const std::string& candidate : panel.scenes) {
            if (ImGui::Selectable(candidate.c_str(), candidate == scene)) {
                chosen = candidate;
            }
        }
        ImGui::EndCombo();
    }
    return chosen;
}

/// @brief The text editors, in a list, and a command for another one.
std::optional<std::string> editTextEditor(ProjectPanelState& panel, const std::string& editor) {
    const auto known = shell::getTextEditors();
    const auto found = std::ranges::find(known, editor, &shell::TextEditorInfo::name);
    std::string label = editor.empty() ? "The first one installed" : "A command";
    if (found != known.end()) {
        label = found->label;
    }
    std::optional<std::string> chosen;
    if (ImGui::BeginCombo("##textEditor", label.c_str())) {
        if (ImGui::IsWindowAppearing()) {
            panel.installedEditors.clear();
            for (const shell::TextEditorInfo& candidate : known) {
                if (shell::findTextEditor(candidate.name, {})) {
                    panel.installedEditors.emplace_back(candidate.name);
                }
            }
        }
        if (ImGui::Selectable("The first one installed", editor.empty())) {
            chosen = "";
        }
        for (const shell::TextEditorInfo& candidate : known) {
            const bool isInstalled =
                std::ranges::find(panel.installedEditors, candidate.name) != panel.installedEditors.end();
            const std::string name{candidate.label};
            if (ImGui::Selectable((isInstalled ? name : name + " (not installed here)").c_str(),
                                  candidate.name == editor)) {
                chosen = std::string{candidate.name};
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SetNextItemWidth(-1.0F);
    if (auto typed = textField("##command", found == known.end() ? editor : std::string{},
                               "or a command: subl -n, C:/tools/editor.exe")) {
        chosen = std::move(typed);
    }
    return chosen;
}

/// @brief The field that edits @p setting, whose value is the literal @p value.
/// @return The new literal once it changed.
std::optional<std::string> editValue(const EditorState& state, ProjectPanelState& panel, const SettingInfo& setting,
                                     const std::string& value) {
    const auto quoted = [](std::optional<std::string> text) {
        return text ? std::optional{project::toLiteral(*text)} : std::nullopt;
    };
    const std::string text = project::readString(value).value_or(std::string{});
    ImGui::SetNextItemWidth(-1.0F);
    switch (setting.kind) {
        case SettingKind::kText:
            return quoted(textField("##text", text, ""));
        case SettingKind::kSwitch: {
            bool isOn = value == "true";
            return ImGui::Checkbox("##switch", &isOn) ? std::optional<std::string>{isOn ? "true" : "false"}
                                                      : std::nullopt;
        }
        case SettingKind::kInteger: {
            int number = static_cast<int>(numberOf(value));
            return ImGui::InputInt("##integer", &number, 0)
                       ? std::optional{project::toLiteral(clampTo(setting, number))}
                       : std::nullopt;
        }
        case SettingKind::kNumber: {
            auto number = static_cast<float>(numberOf(value));
            constexpr double kSteps = 100.0;
            return ImGui::SliderFloat("##slider", &number, static_cast<float>(setting.least),
                                      static_cast<float>(setting.most), "%.2f", ImGuiSliderFlags_AlwaysClamp)
                       ? std::optional{project::toLiteral(std::round(static_cast<double>(number) * kSteps) / kSteps)}
                       : std::nullopt;
        }
        case SettingKind::kNumbers:
            return editNumbers(setting, value);
        case SettingKind::kColor:
            return editColor(value);
        case SettingKind::kScene:
            return quoted(editScene(state, panel, text));
        case SettingKind::kTextEditor:
            return quoted(editTextEditor(panel, text));
    }
    return std::nullopt;
}

/// @brief A line of a page: the name of @p setting, its field, and what it is for.
void drawSetting(const EditorState& state, ProjectPanelState& panel, const SettingInfo& setting) {
    project::ProjectText& text = panel.draft.text();
    const ValueText value = text.find(setting.path);
    ImGui::PushID(std::string{setting.path}.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(std::string{setting.label}.c_str());
    if (ImGui::IsItemHovered()) {
        gui::tooltip(std::format("engine.settings.{}", setting.path));
    }
    ImGui::TableNextColumn();
    if (value.isEditable()) {
        const bool isGiven = value.source != ValueSource::kAbsent;
        if (const auto edited =
                editValue(state, panel, setting, isGiven ? value.text : std::string{setting.fallback})) {
            text.set(setting.path, *edited);
        }
    } else {
        // What the file computes is its own: it is shown, and changed there.
        ImGui::BeginDisabled();
        std::string shown = value.source == ValueSource::kSeveral ? "Several values" : value.text;
        ImGui::SetNextItemWidth(-1.0F);
        ImGui::InputText("##computed", shown.data(), shown.size() + 1, ImGuiInputTextFlags_ReadOnly);
        ImGui::EndDisabled();
    }
    std::string help{setting.help};
    if (value.source == ValueSource::kComputed) {
        help += ". The file computes it: change it there";
    } else if (value.source == ValueSource::kSeveral) {
        help += ". The file gives one per branch of an if: change them there";
    } else if (value.source == ValueSource::kFallback) {
        help += ". The command line may give another one";
    }
    if (!setting.plugin.empty() && !state.app->hasPlugin(setting.plugin)) {
        help += std::format(". Read once the game has {} (Plugins)", setting.plugin);
    }
    hint(help);
    ImGui::PopID();
}

/// @brief The page @p page: its settings, one per line.
void drawSettings(const EditorState& state, ProjectPanelState& panel, SettingsPage page) {
    if (!ImGui::BeginTable("##settings", 2, ImGuiTableFlags_SizingStretchProp)) {
        return;
    }
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, kLabelWidth);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
    for (const SettingInfo& setting : project::getSettings()) {
        if (setting.page == page) {
            drawSetting(state, panel, setting);
        }
    }
    ImGui::EndTable();
}

/// @return The plugins of the game that bring @p plugin, by name: "aylo.Mesh, aylo.Ui". Not the editor, which the game
/// does not have.
std::string broughtBy(const EditorState& state, std::string_view plugin) {
    std::string names;
    for (const PluginRow& row : collectPlugins(*state.app, plugin).loaded) {
        if (row.name == plugin) {
            for (const std::string& name : row.requiredBy) {
                if (!project::isImplicitPlugin(name)) {
                    names += std::format("{}{}", names.empty() ? "" : ", ", name);
                }
            }
        }
    }
    return names;
}

/// @brief A line of the page of the plugins: whether the game has @p name, and what it is for.
void drawPlugin(const EditorState& state, ProjectPanelState& panel, const std::string& name, bool canChange) {
    project::ProjectText& text = panel.draft.text();
    const project::PluginListed listed = text.isListed(name);
    // Not named, but there: another one needs it.
    const std::string bringers =
        listed == project::PluginListed::kNo && state.app->hasPlugin(name) ? broughtBy(state, name) : std::string{};
    ImGui::PushID(name.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    bool isOn = listed == project::PluginListed::kAll || !bringers.empty();
    ImGui::BeginDisabled(!canChange || !bringers.empty());
    if (ImGui::Checkbox(name.c_str(), &isOn)) {
        if (isOn) {
            text.addPlugin(name);
        } else {
            text.removePlugin(name);
        }
    }
    ImGui::EndDisabled();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    const std::string_view use = project::describePlugin(name);
    ImGui::PushTextWrapPos(0.0F);
    ImGui::TextUnformatted(use.empty() ? "A plugin of the game" : std::string{use}.c_str());
    ImGui::PopTextWrapPos();
    if (!bringers.empty()) {
        hint(std::format("Brought by {}", bringers));
    } else if (listed == project::PluginListed::kSome) {
        wrappedTone("In some of the lists of the file only: tick it to have it in each", gui::Tone::kWarning);
    } else if (listed == project::PluginListed::kNo && state.app->hasPlugin(name)) {
        hint("The editor has it. Tick it for the game to have it too");
    }
    ImGui::PopID();
}

/// @brief The page of the plugins.
void drawPlugins(const EditorState& state, ProjectPanelState& panel) {
    hint("What your game can use. An exported game holds only the plugins ticked here, and what they need.");
    const std::size_t lists = panel.draft.text().getPluginListCount();
    const bool canChange = lists > 0 || panel.draft.text().find("plugins").source == ValueSource::kAbsent;
    if (!canChange) {
        wrappedTone("project.luau computes its list of plugins: change it there", gui::Tone::kWarning);
    } else if (lists > 1) {
        hint(
            std::format("project.luau has {} lists of plugins, one per branch of an if: a plugin ticked here goes in "
                        "each of them.",
                        lists));
    }
    ImGui::SetNextItemWidth(-1.0F);
    ImGui::InputTextWithHint("##pluginFilter", "Search", panel.pluginFilter.data(), panel.pluginFilter.size());
    if (!ImGui::BeginTable("##plugins", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        return;
    }
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, kLabelWidth + 20.0F);
    ImGui::TableSetupColumn("use", ImGuiTableColumnFlags_WidthStretch);
    const std::string_view filter{panel.pluginFilter.data()};
    for (const std::string& name : state.app->getPluginRegistry().getNames()) {
        const bool isKept =
            gui::containsIgnoringCase(name, filter) || gui::containsIgnoringCase(project::describePlugin(name), filter);
        if (isKept && !project::isImplicitPlugin(name)) {
            drawPlugin(state, panel, name, canChange);
        }
    }
    ImGui::EndTable();
}

/// @return Why the changes cannot be applied now; "": they can.
std::string whyNotNow(const EditorState& state, const ProjectPanelState& panel) {
    if (state.play.isPlaying()) {
        return "Stop the game first";
    }
    if (panel.draft.isStale()) {
        return "project.luau changed outside of the editor: Revert reads it again";
    }
    for (const SettingInfo& setting : project::getSettings()) {
        if (setting.isRequired && project::readString(panel.draft.text().find(setting.path).text) == "") {
            return std::format("{} / {} is empty", project::nameOf(setting.page), setting.label);
        }
    }
    if (const std::string_view unsaved = state.getUnsavedDocument(); !unsaved.empty()) {
        return std::format("Save {} first: the game reloads", unsaved);
    }
    // A scene that names a component nobody has cannot be read again: what is not saved in it would be lost.
    if (!panel.draft.getRemovedPlugins().empty() && !state.unsaved.empty()) {
        return "Save your scenes first: they are read again without the plugins you removed";
    }
    return {};
}

/// @brief The bottom of the window: what the changes do, and the buttons.
void drawFooter(EditorState& state, ProjectPanelState& panel, const std::filesystem::path& file) {
    ImGui::Separator();
    const bool isChanged = panel.draft.isChanged();
    const std::string problem = isChanged ? whyNotNow(state, panel) : std::string{};
    ImGui::BeginDisabled(!isChanged || !problem.empty());
    if (gui::toneButton("Apply", gui::Tone::kSuccess)) {
        const auto applied = panel.draft.apply();
        panel.message = applied ? std::string{} : applied.error();
        if (applied) {
            state.status = "project.luau written: the game reloads";
        }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!isChanged);
    if (ImGui::Button("Revert")) {
        panel.draft.revert();
        panel.message.clear();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Open project.luau") && !shell::openInTextEditor(state.textEditor, file)) {
        panel.message = std::format("Could not run '{}': choose a text editor in Editor", state.textEditor);
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    if (!problem.empty()) {
        wrappedTone(problem, gui::Tone::kWarning);
    } else if (!panel.message.empty()) {
        wrappedTone(panel.message, gui::Tone::kDanger);
    } else if (const auto removed = panel.draft.getRemovedPlugins(); !removed.empty()) {
        wrappedTone(std::format("Without {}, the scenes that use what it adds no longer open", removed.front()),
                    gui::Tone::kWarning);
    } else if (isChanged) {
        hint("Apply writes project.luau, and the game reloads. Your scene stays open.");
    }
}
}  // namespace

void drawProjectSettingsPanel(EditorState& state) {
    ProjectPanelState& panel = state.session->projectPanel;
    if (!panel.isOpen || state.assets.empty()) {
        return;
    }
    const std::filesystem::path file = state.assets.parent_path() / core::layout::kProjectFile;
    panel.draft.follow(file);
    const ImGuiViewport& screen = *ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(screen.GetCenter(), ImGuiCond_FirstUseEver, ImVec2{0.5F, 0.5F});
    ImGui::SetNextWindowSize(kFirstSize, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Project settings", &panel.isOpen, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
        const float footer = ImGui::GetFrameHeightWithSpacing() + (ImGui::GetStyle().ItemSpacing.y * 2.0F);
        if (ImGui::BeginChild("##pages", ImVec2{kPagesWidth, -footer}, ImGuiChildFlags_Borders)) {
            for (const SettingsPage page : kPages) {
                if (ImGui::Selectable(std::string{project::nameOf(page)}.c_str(), panel.page == page)) {
                    panel.page = page;
                }
            }
        }
        ImGui::EndChild();
        ImGui::SameLine();
        if (ImGui::BeginChild("##page", ImVec2{0.0F, -footer})) {
            if (panel.page == SettingsPage::kPlugins) {
                drawPlugins(state, panel);
            } else {
                drawSettings(state, panel, panel.page);
            }
        }
        ImGui::EndChild();
        drawFooter(state, panel, file);
    }
    ImGui::End();
}

}  // namespace aylo::editor::panels
