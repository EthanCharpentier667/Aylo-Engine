/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorPlugin
*/

#include "EditorPlugin.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <glm/ext/vector_uint2.hpp>
#include <ios>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "EditorState.hpp"
#include "aylo/contract/platform/IPlatform.hpp"
#include "aylo/contract/platform/WindowPlacement.hpp"
#include "aylo/contract/platform/event/Event.hpp"
#include "aylo/contract/renderer/IRenderer.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/schedule/Schedules.hpp"
#include "core/layout/Layout.hpp"
#include "core/system/CacheDirectory.hpp"
#include "editor/EditorSession.hpp"
#include "editor/anim/AnimationHold.hpp"
#include "editor/gui/GuiContext.hpp"
#include "editor/gui/GuiInput.hpp"
#include "editor/gui/GuiMesh.hpp"
#include "editor/panels/MaterialDrop.hpp"
#include "editor/panels/MissingPlugins.hpp"
#include "editor/panels/Panels.hpp"
#include "editor/panels/PartView.hpp"
#include "editor/panels/ScenePreviews.hpp"
#include "editor/play/OnlinePlay.hpp"
#include "editor/play/PlaySession.hpp"
#include "editor/scene/Isolation.hpp"
#include "editor/scene/KeptEditor.hpp"
#include "editor/scene/KeptEditorFile.hpp"
#include "editor/shell/TextEditor.hpp"
#include "editor/shell/WindowFile.hpp"
#include "plugins/capsule/CapsulePlugin.hpp"
#include "plugins/graphics/CursorCapture.hpp"
#include "plugins/graphics/GraphicsPlugin.hpp"
#include "plugins/graphics/PlatformEventFilter.hpp"
#include "plugins/graphics/ToolFrame.hpp"

namespace aylo::editor {

namespace {
constexpr float kLeftShare = 0.2F;     ///< Share of the window the Hierarchy takes in the default layout.
constexpr float kRightShare = 0.25F;   ///< Share of what is left the Inspector takes.
constexpr float kBottomShare = 0.25F;  ///< Share of what is left the Assets and the Stats take.
constexpr int kLayoutVersion =
    10;  ///< Raised when the panels change, so a kept layout is not read with the wrong ones.
constexpr const char* kWindowFile = "window.txt";  ///< Where the window's placement is kept, next to the layout.
constexpr float kFallbackFrame = 1.0F / 60.0F;     ///< The duration of the first frame, which has no previous one.

/// @return Where the layout of the panels is kept: the user's cache, as the editor is a tool and not a game's data.
std::filesystem::path layoutFilePath() {
    const std::filesystem::path cache = core::system::getCacheDirectory();
    // Versioned: a layout kept by an editor with other panels would leave the new ones floating.
    return cache.empty() ? std::filesystem::path{}
                         : cache / core::layout::kUserFolder / "editor" / std::format("layout-{}.ini", kLayoutVersion);
}

/// How many frames the panels of a default layout are put in front in: it has its tabs from the second one.
constexpr int kFramesToFront = 6;

/// @return Whether a dock node holds nothing yet: no layout was read from the file.
bool isEmpty(const ImGuiDockNode* node) { return node == nullptr || (node->IsLeafNode() && node->Windows.Size == 0); }

/// @brief Docks the panels as by default: the Hierarchy on the left, the Inspector on the right, the Assets and the
/// Stats below, the game in the middle.
void buildDefaultLayout(ImGuiID dockspace) {
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
    ImGuiID center = dockspace;
    const ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, kLeftShare, nullptr, &center);
    const ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, kRightShare, nullptr, &center);
    const ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, kBottomShare, nullptr, &center);
    ImGui::DockBuilderDockWindow("Hierarchy", left);
    ImGui::DockBuilderDockWindow("Inspector", right);
    ImGui::DockBuilderDockWindow("Assets", bottom);
    ImGui::DockBuilderDockWindow("Stats", bottom);
    ImGui::DockBuilderDockWindow("Plugins", bottom);
    ImGui::DockBuilderDockWindow("Behaviours", bottom);
    ImGui::DockBuilderDockWindow("Particles", bottom);
    ImGui::DockBuilderDockWindow("Console", bottom);
    ImGui::DockBuilderDockWindow("Server", bottom);
    ImGui::DockBuilderDockWindow("Animation", center);
    ImGui::DockBuilderDockWindow("Animator", center);
    ImGui::DockBuilderDockWindow("Scene", center);
    ImGui::DockBuilderDockWindow("Game", center);
    ImGui::DockBuilderFinish(dockspace);
}

/// @brief Fills the dockspace over the window, and docks the panels as by default when there is no layout yet.
void drawDockspace(EditorState& state) {
    const ImGuiID dockspace = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());
    const bool firstFrame = std::exchange(state.buildLayout, false);
    if (state.resetLayout || (firstFrame && isEmpty(ImGui::DockBuilderGetNode(dockspace)))) {
        state.resetLayout = false;
        buildDefaultLayout(dockspace);
        state.framesToFront = kFramesToFront;
    }
    state.keepTabs = firstFrame;
}

/// @brief Tells ImGui the size of the window, the density of its pixels and how long the last frame took, and scales
/// the panels to the desktop's content scale.
void beginFrameIo(EditorState& state, contract::platform::IPlatform& platform) {
    state.platform = &platform;
    const glm::uvec2 window = platform.getWindowSize();
    const glm::uvec2 framebuffer = platform.getFramebufferSize();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2{static_cast<float>(window.x), static_cast<float>(window.y)};
    io.DisplayFramebufferScale = ImVec2{static_cast<float>(framebuffer.x) / static_cast<float>(std::max(window.x, 1U)),
                                        static_cast<float>(framebuffer.y) / static_cast<float>(std::max(window.y, 1U))};
    // A scaled screen (200%) where the window is measured in pixels (X11, Windows): the panels are drawn bigger.
    state.context->setScale(gui::interfaceScale(platform.getContentScale().x, io.DisplayFramebufferScale.x));
    const double now = platform.getTime();
    io.DeltaTime = state.lastTime > 0.0 ? std::max(static_cast<float>(now - state.lastTime), 1.0e-5F) : kFallbackFrame;
    state.lastTime = now;
    // The system's clipboard, through the platform: ImGui copies and pastes with it, and "Copy as Luau" fills it.
    ImGuiPlatformIO& platformIo = ImGui::GetPlatformIO();
    platformIo.Platform_ClipboardUserData = &state;
    platformIo.Platform_SetClipboardTextFn = [](ImGuiContext* /*context*/, const char* text) {
        auto* editor = static_cast<EditorState*>(ImGui::GetPlatformIO().Platform_ClipboardUserData);
        editor->platform->setClipboardText(text);
    };
    platformIo.Platform_GetClipboardTextFn = [](ImGuiContext* /*context*/) -> const char* {
        auto* editor = static_cast<EditorState*>(ImGui::GetPlatformIO().Platform_ClipboardUserData);
        editor->clipboard = editor->platform->getClipboardText();
        return editor->clipboard.c_str();
    };
    state.frameTimes.at(state.frameCursor) = io.DeltaTime * 1000.0F;
    state.frameCursor = (state.frameCursor + 1) % state.frameTimes.size();
}

/// @brief Keeps where the window is, for the next App (a rebuild makes a new window) and, when it moved or changed
/// size, for the next run.
void keepWindow(EditorState& state, const contract::platform::IPlatform& platform) {
    const std::optional<contract::platform::WindowPlacement> current = platform.getPlacement();
    if (!current) {
        return;
    }
    std::optional<contract::platform::WindowPlacement>& kept = state.session->window;
    const contract::platform::WindowPlacement next = shell::keepPlacement(kept.value_or(shell::kFirstWindow), *current);
    if (kept == next) {
        return;
    }
    kept = next;
    state.windowChanged = true;
}

/// @return What was open the last time the editor ran on this game, whose settings name the scene @p start; nothing the
/// first time, when the settings name another scene since, or when none of it is left. From now on, what is open is
/// kept there.
std::optional<scene::KeptEditor> readLastRun(EditorState& state, const std::string& start) {
    if (state.windowFile.empty() || state.assets.empty()) {
        return std::nullopt;
    }
    const std::filesystem::path file =
        scene::keptEditorFile(state.windowFile.parent_path(), state.assets.parent_path());
    state.session->keptWriter.follow(file, start);
    std::ifstream stream{file, std::ios::binary};
    const std::string text{std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
    std::optional<scene::KeptEditor> kept = scene::readKeptEditor(text, start);
    return kept && scene::keepExisting(*kept, state.assets) ? std::move(kept) : std::nullopt;
}

/// @brief Writes the kept placement once the window is still: not at every pixel of a drag.
void writeWindow(EditorState& state) {
    constexpr double kStillFor = 0.5;  // seconds
    if (std::exchange(state.windowChanged, false)) {
        state.windowMovedAt = state.lastTime;
        state.windowUnwritten = true;
    }
    if (state.windowUnwritten && state.lastTime - state.windowMovedAt >= kStillFor) {
        state.windowUnwritten = false;
        if (!state.windowFile.empty() && state.session->window) {
            shell::writeWindowFile(state.windowFile, *state.session->window);
        }
    }
}

/// @brief The tool frame: builds the panels of the editor and hands their mesh to the renderer, over the window.
/// @brief Lends the cursor to the game only in its Game panel: while it plays, the panel has the focus and Escape did
/// not free it; tells the input bridge whether the game holds it captured, and the user how to get it back.
void lendCursor(EditorState& state) {
    ecs::Resources& resources = state.world->getResources();
    const bool playing = state.play.isPlaying() && !state.app->getSchedules().isPaused();
    if (!playing) {
        state.input->resetCursorFreed();
    }
    state.input->setPlaying(playing);
    resources.getMut<plugins::graphics::ToolFrame>()->lendsCursor =
        gui::GuiInput::lendsCursor(playing, state.input->getViewport().focused, state.input->isCursorFreed());
    const bool captured = resources.has<plugins::graphics::CursorCapture>() &&
                          resources.get<plugins::graphics::CursorCapture>()->captured;
    if (captured && !state.cursorCaptured) {
        state.status = "The game captured the cursor: Escape frees it, a click on the game gives it back";
    }
    state.cursorCaptured = captured;
    state.input->setCursorCaptured(captured);
}

void runFrame(EditorState& state, contract::platform::IPlatform& platform, contract::renderer::IRenderer& renderer) {
    state.context->makeCurrent();
    if (std::exchange(state.restoreKept, false)) {  // a rebuild: open what the previous App's editor was editing
        panels::restoreEditor(state);
        panels::finishAfterReload(state);
    } else if (!state.startScene.empty()) {  // the capsule files are read once every plugin is built: open it now
        const std::string start = std::exchange(state.startScene, {});
        if (std::filesystem::path{start}.extension() == ".scene") {
            panels::openScene(state, start);
        } else {
            panels::openPrefab(state, start);  // an actor opens alone, as a double-click in the Assets does
        }
    }
    if (!state.windowTitle.empty()) {
        platform.setTitle(std::exchange(state.windowTitle, {}));
    }
    beginFrameIo(state, platform);
    keepWindow(state, platform);
    writeWindow(state);
    ImGui::NewFrame();
    // What the panels showed last frame, before they are drawn: what they show now lives until the frame ends.
    state.thumbnails.update(*state.world, state.assets, renderer);
    state.assetPreview.update(*state.world, state.assets, renderer);
    panels::drawToolbar(state, platform);
    drawDockspace(state);
    panels::drawGamePanel(state, renderer);
    lendCursor(state);
    panels::drawActorPanel(state, renderer);
    panels::drawAnimationPanel(state, renderer);
    panels::drawScenePanel(state, renderer);
    panels::drawHierarchyPanel(state);
    panels::drawInspectorPanel(state);
    panels::drawAssetsPanel(state);
    panels::drawStatsPanel(state, renderer);
    panels::drawParticlesPanel(state);
    panels::drawAnimatorPanel(state, renderer);
    panels::endUnusedPart(state);
    panels::endPreviews(state, renderer);
    panels::drawConsolePanel(state);
    panels::drawServerPanel(state);
    panels::drawPluginsPanel(state);
    panels::drawBehavioursPanel(state);
    panels::drawExportPanel(state);
    panels::drawProjectSettingsPanel(state);
    panels::drawDialogs(state);
    state.session->toasts.update();
    state.session->toasts.draw();
    if (std::exchange(state.keepTabs, false)) {
        // Every panel took the focus as it appeared: the last one would be put in front, whatever the kept layout says.
        ImGui::SetWindowFocus(nullptr);
    }
    if (state.framesToFront > 0) {
        // Else the last panel drawn is, whichever it is: a game starts with its files and its scene. One after the
        // other: a tab is put in front by the panel that has the focus when the next frame starts.
        --state.framesToFront;
        if (state.framesToFront == kFramesToFront / 2) {
            ImGui::SetWindowFocus("Assets");
        } else if (state.framesToFront == 0) {
            ImGui::SetWindowFocus("Scene");
        }
    }
    if (state.framesToGame > 0) {  // after the panels: one that appears takes the focus
        --state.framesToGame;
        ImGui::SetWindowFocus("Game");
    }
    panels::settleMaterial(state);
    panels::endEditStep(state);
    if (!platform.isOpen()) {  // the last frame
        static_cast<void>(panels::saveChangedGraphs(state));
    }
    panels::keepEditor(state);
    state.session->online.update(*state.supervisor);
    std::vector<ecs::Entity> previewed;
    if (state.animationPreview) {
        previewed.push_back(state.animationPreview->animated);
    }
    if (state.partPreview) {
        previewed.push_back(state.partPreview->model.animated);
    }
    anim::holdAnimators(*state.world, state.play.isPlaying(), std::move(previewed));
    ImGui::Render();
    ImDrawData& drawData = *ImGui::GetDrawData();
    gui::updateTextures(drawData, renderer);
    renderer.drawMesh(gui::buildMesh(drawData));
}
}  // namespace

EditorPlugin::EditorPlugin(EditorOptions options) : _options{std::move(options)} {}

std::string_view EditorPlugin::getName() const noexcept { return kName; }

std::span<const std::string_view> EditorPlugin::getDependencies() const noexcept {
    static constexpr std::array<std::string_view, 2> kDependencies{plugins::graphics::GraphicsPlugin::kName,
                                                                   plugins::capsule::CapsulePlugin::kName};
    return kDependencies;
}

void EditorPlugin::build(ecs::App& app) {
    if (!_options.session) {
        _options.session = std::make_shared<EditorSession>(_options.captureOutput);
    }
    const std::filesystem::path layoutFile = _options.layoutFile.value_or(layoutFilePath());
    const auto state = std::make_shared<EditorState>(app, layoutFile, _options.session);
    if (!layoutFile.empty()) {
        state->windowFile = layoutFile.parent_path() / kWindowFile;
    }
    state->session->prompt.forget();  // the modules are new: what was kept for completion is not theirs
    play::OnlinePlay& online = state->session->online;
    if (online.isActive() && app.getSchedules().getRunMode() == ecs::RunMode::kClient) {
        // Play online: this App is the client of the server. The game runs at once, and the scene is not shown: the
        // world is the server's.
        online.adopt();
        state->play.play(app);
        state->status = "Online: playing as a client of the server";
        state->showGameInFront();
    } else {
        if (online.isActive()) {  // the engine could not build a client and went back to its previous mode
            online.fail("The game could not be built as a client: see the Console");
        }
        // The editor starts editing: the gameplay waits for Play (Startup still runs, so the game sets itself up).
        play::PlaySession::edit(app);
        if (!state->session->kept && state->session->reopenScene.empty()) {
            state->session->kept = readLastRun(*state, _options.scene);
        }
        // Rebuilt (a reload, back from an online Play), or run again: what was edited is opened again. Else the scene
        // to start on.
        state->restoreKept = state->session->kept.has_value();
        if (!state->restoreKept) {
            state->startScene =
                state->session->reopenScene.empty() ? _options.scene : std::move(state->session->reopenScene);
        }
        state->session->reopenScene.clear();
    }
    state->windowTitle =
        _options.gameTitle.empty() ? "AYLO Editor" : std::format("AYLO Editor - {}", _options.gameTitle);
    state->textEditor = _options.textEditor.empty() ? shell::defaultTextEditor() : _options.textEditor;
    state->scriptEntries = _options.scriptEntries;
    scene::addHoldActorSystem(app);
    anim::addHoldAnimatorsSystems(app);
    anim::holdAnimators(app.getWorld(), state->play.isPlaying(), {});
    ecs::Resources& resources = app.getWorld().getResources();
    // The graphics plugin, which this one requires, inserted both hooks; they live and die with this App.
    resources.getMut<plugins::graphics::PlatformEventFilter>()->filter =
        [input = state->input](contract::platform::Event& event) { return input->filter(event); };
    // The window is the editor's, not the game's: where the previous App's was, else where the last run left it.
    if (!state->session->window) {
        state->session->window = shell::readWindowFile(state->windowFile).value_or(shell::kFirstWindow);
    }
    resources.getMut<plugins::graphics::ToolFrame>()->window = state->session->window;
    resources.getMut<plugins::graphics::ToolFrame>()->draw = [state](contract::platform::IPlatform& platform,
                                                                     contract::renderer::IRenderer& renderer) {
        runFrame(*state, platform, renderer);
    };
}

}  // namespace aylo::editor
