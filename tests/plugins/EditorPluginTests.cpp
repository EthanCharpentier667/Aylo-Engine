/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorPluginTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "FakeBackend.hpp"
#include "aylo/contract/platform/event/Event.hpp"
#include "aylo/contract/platform/input/Key.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/event/EventCursor.hpp"
#include "aylo/ecs/exceptions/PluginException.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "editor/EditorPlugin.hpp"
#include "editor/EditorSession.hpp"
#include "editor/scene/KeptEditor.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/capsule/CapsulePlugin.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/graphics/Light.hpp"
#include "plugins/graphics/PlatformEventFilter.hpp"
#include "plugins/graphics/ToolFrame.hpp"
#include "plugins/graphics/WindowEvents.hpp"  // IWYU pragma: keep
#include "plugins/input/InputEvents.hpp"      // IWYU pragma: keep
#include "plugins/input/InputPlugin.hpp"
#include "plugins/transform/TransformPlugin.hpp"

namespace {
namespace event = aylo::contract::platform::event;
using aylo::contract::platform::Event;
using aylo::contract::platform::input::Key;
using aylo::contract::platform::input::MouseButton;

/// @brief An App with the drawing plugins over the fake backend, and the editor, which keeps no layout file.
class EditorApp {
  public:
    EditorApp()
        : EditorApp{aylo::editor::EditorOptions{.layoutFile = std::filesystem::path{}, .captureOutput = false}} {}

    /// @param options The editor's options; @p assets, when given, the game's assets.
    explicit EditorApp(aylo::editor::EditorOptions options, const std::filesystem::path& assets = {})
        : _state{std::make_shared<aylo::test::plugins::FakeBackendState>()}, _app{aylo::ecs::RunMode::kClient} {
        if (!assets.empty()) {
            _app.insertResource(aylo::plugins::AssetDirectory{.path = assets});
        }
        aylo::test::plugins::addDrawingPlugins(_app, aylo::test::plugins::makeFakeRegistry(_state),
                                               aylo::test::plugins::makeFakeSettings());
        _app.addPlugin(aylo::plugins::capsule::CapsulePlugin{});
        _app.addPlugin(aylo::editor::EditorPlugin{std::move(options)});
    }
    ~EditorApp() = default;
    EditorApp(const EditorApp& other) = delete;
    EditorApp& operator=(const EditorApp& other) = delete;
    EditorApp(EditorApp&& other) = delete;
    EditorApp& operator=(EditorApp&& other) = delete;

    [[nodiscard]] aylo::ecs::App& app() noexcept { return _app; }
    [[nodiscard]] aylo::test::plugins::FakeBackendState& state() noexcept { return *_state; }

    /// @return What the window's filter says of @p received, which it may have changed.
    [[nodiscard]] bool filter(Event& received) {
        return _app.getWorld().getResources().getMut<aylo::plugins::graphics::PlatformEventFilter>()->filter(received);
    }

  private:
    std::shared_ptr<aylo::test::plugins::FakeBackendState> _state;  ///< Drives the fakes.
    aylo::ecs::App _app;                                            ///< The App under test.
};

constexpr int kLayoutFrames = 4;  ///< Frames the docking takes to give every panel its size.

/// @brief Runs @p count frames of @p editor.
void runFrames(EditorApp& editor, int count) {
    for (int frame = 0; frame < count; ++frame) {
        editor.app().runFrame();
    }
}
}  // namespace

TEST(EditorPlugin, IsNamedLikeTheLibraryEntryRegistersIt) {
    EXPECT_EQ(aylo::editor::EditorPlugin::kName, "aylo.Editor");
    EXPECT_EQ(aylo::editor::EditorPlugin{}.getName(), "aylo.Editor");
}

TEST(EditorPlugin, RequiresTheGraphicsAndCapsulePlugins) {
    const aylo::editor::EditorPlugin plugin{aylo::editor::EditorOptions{.layoutFile = std::filesystem::path{}}};
    const auto dependencies = plugin.getDependencies();
    ASSERT_EQ(dependencies.size(), 2U);
    EXPECT_EQ(dependencies[0], "aylo.graphics");
    EXPECT_EQ(dependencies[1], "aylo.Capsule");
}

TEST(EditorPlugin, IsRefusedWithoutTheGraphicsPlugin) {
    aylo::ecs::App app{aylo::ecs::RunMode::kClient};
    EXPECT_THROW(app.addPlugin(aylo::editor::EditorPlugin{
                     aylo::editor::EditorOptions{.layoutFile = std::filesystem::path{}, .captureOutput = false}}),
                 aylo::ecs::exceptions::PluginException);
}

TEST(EditorPlugin, SetsTheTwoHooksOfTheGraphicsPlugin) {
    EditorApp editor;
    const aylo::ecs::Resources& resources = editor.app().getWorld().getResources();
    EXPECT_TRUE(static_cast<bool>(resources.get<aylo::plugins::graphics::PlatformEventFilter>()->filter));
    EXPECT_TRUE(static_cast<bool>(resources.get<aylo::plugins::graphics::ToolFrame>()->draw));
}

TEST(EditorPlugin, HidesTheMouseFromTheGameOutsideItsPanel) {
    EditorApp editor;
    Event moved = event::MouseMoved{.position = {400.0F, 300.0F}};
    Event pressed = event::MouseButtonPressed{.button = MouseButton::kLeft};
    Event released = event::MouseButtonReleased{.button = MouseButton::kLeft};
    Event scrolled = event::MouseScrolled{.offset = {0.0F, 1.0F}};
    EXPECT_FALSE(editor.filter(moved));
    EXPECT_FALSE(editor.filter(pressed));
    EXPECT_FALSE(editor.filter(released));
    EXPECT_FALSE(editor.filter(scrolled));
}

TEST(EditorPlugin, HidesTheKeyboardFromTheGameWithoutTheFocusOnItsPanel) {
    EditorApp editor;
    Event pressed = event::KeyPressed{.key = Key::kA};
    Event typed = event::TextEntered{.codepoint = U'a'};
    EXPECT_FALSE(editor.filter(pressed));
    EXPECT_FALSE(editor.filter(typed));
}

TEST(EditorPlugin, AlwaysTellsTheGameAKeyWasReleased) {
    EditorApp editor;
    Event released = event::KeyReleased{.key = Key::kA};
    EXPECT_TRUE(editor.filter(released));
}

TEST(EditorPlugin, LetsTheWindowClosingAndFocusThrough) {
    EditorApp editor;
    Event closed = event::Closed{};
    Event focus = event::FocusChanged{.focused = true};
    Event pad = event::GamepadConnected{};
    EXPECT_TRUE(editor.filter(closed));
    EXPECT_TRUE(editor.filter(focus));
    EXPECT_TRUE(editor.filter(pad));
}

TEST(EditorPlugin, HidesTheWindowResizeFromTheGameUntilThereIsAScene) {
    EditorApp editor;
    Event resized = event::Resized{.width = 1024, .height = 768};
    EXPECT_FALSE(editor.filter(resized));
}

TEST(EditorPlugin, BuildsItsPanelsWhenTheFrameEnds) {
    EditorApp editor;
    editor.app().runFrame();
    ASSERT_EQ(editor.state().meshes.size(), 1U);
    const aylo::contract::renderer::Mesh& mesh = editor.state().meshes.front();
    EXPECT_FALSE(mesh.vertices.empty());
    EXPECT_FALSE(mesh.commands.empty());
    EXPECT_EQ(mesh.indices.size() % 3, 0U);
    EXPECT_TRUE(
        std::ranges::all_of(mesh.indices, [&mesh](std::uint32_t index) { return index < mesh.vertices.size(); }));
}

TEST(EditorPlugin, GivesTheRendererItsFontTexture) {
    EditorApp editor;
    editor.app().runFrame();
    EXPECT_GE(editor.state().createdTextures.size(), 1U);
}

TEST(EditorPlugin, StopsRemakingItsFontTextureOnceTheGlyphsAreKnown) {
    EditorApp editor;
    // The atlas grows as panels draw glyphs for the first time: each growth sends it whole, a few times at the start.
    for (int frame = 0; frame < 5; ++frame) {
        editor.app().runFrame();
    }
    const std::size_t created = editor.state().createdTextures.size();
    const std::size_t destroyed = editor.state().destroyedTextures.size();
    for (int frame = 0; frame < 5; ++frame) {
        editor.app().runFrame();
    }
    EXPECT_EQ(editor.state().createdTextures.size(), created);
    EXPECT_EQ(editor.state().destroyedTextures.size(), destroyed);
}

TEST(EditorPlugin, DestroysTheFontTextureItReplaces) {
    EditorApp editor;
    for (int frame = 0; frame < 5; ++frame) {
        editor.app().runFrame();
    }
    // Every texture made but the last one was replaced, and the renderer was told to free it.
    EXPECT_EQ(editor.state().destroyedTextures.size() + 1, editor.state().createdTextures.size());
}

TEST(EditorPlugin, DrawsEveryCommandInsideTheFramebuffer) {
    EditorApp editor;
    editor.app().runFrame();
    for (const auto& command : editor.state().meshes.front().commands) {
        EXPECT_GE(command.clipMin.x, 0.0F);
        EXPECT_GE(command.clipMin.y, 0.0F);
        EXPECT_LE(command.clipMax.x, 800.0F);
        EXPECT_LE(command.clipMax.y, 600.0F);
        EXPECT_LE(command.indexOffset + command.indexCount, editor.state().meshes.front().indices.size());
    }
}

TEST(EditorPlugin, AsksForTheSceneToBeDrawnAsBigAsItsGamePanel) {
    EditorApp editor;
    editor.state().sceneTexture = {.index = 1, .generation = 1};
    runFrames(editor, kLayoutFrames);
    ASSERT_FALSE(editor.state().sceneSizeRequests.empty());
    const auto& request = editor.state().sceneSizeRequests.back();
    ASSERT_TRUE(request.has_value());
    // A panel inside an 800x600 window: smaller than it, and not a sliver.
    EXPECT_GT(request->x, 100U);
    EXPECT_GT(request->y, 100U);
    EXPECT_LT(request->x, 800U);
    EXPECT_LT(request->y, 600U);
}

TEST(EditorPlugin, LightsTheScenePanelWithItsOwnLightWhileTheWorldHasNone) {
    EditorApp editor;
    editor.state().draws3D = true;
    runFrames(editor, 12);                          // the Scene panel comes in front of a default layout
    ASSERT_EQ(editor.state().previews.size(), 1U);  // the panels behind it ask for nothing
    const aylo::contract::renderer::ScenePreview& scene = editor.state().previews.begin()->second;
    EXPECT_TRUE(scene.view3D);
    EXPECT_FALSE(scene.lines.empty());  // the grid
    EXPECT_TRUE(scene.lighting);
    editor.app().getWorld().spawn(aylo::plugins::graphics::Light3D{});
    runFrames(editor, 1);
    EXPECT_FALSE(editor.state().previews.begin()->second.lighting);
}

namespace {
/// @brief Drags @p button from @p from by @p by, a frame for each step a person's hand takes, then lets it go.
/// @return Where the camera of the Scene panel, the only preview shown, is in the end.
glm::vec3 cameraAfterDrag(EditorApp& editor, MouseButton button, glm::vec2 from, glm::vec2 by) {
    editor.state().frames.push_back({event::MouseMoved{.position = from}});
    runFrames(editor, 2);  // a panel is under the mouse once a frame has seen the mouse there
    editor.state().frames.push_back({event::MouseButtonPressed{.button = button}});
    editor.app().runFrame();
    editor.state().frames.push_back({event::MouseMoved{.position = from + by, .delta = by}});
    runFrames(editor, 2);
    editor.state().frames.push_back({event::MouseButtonReleased{.button = button}});
    runFrames(editor, 2);
    return editor.state().previews.at(0).view3D->position;
}
}  // namespace

TEST(EditorPlugin, MovesTheCameraOfAPictureOnlyWithADragBegunOnIt) {
    EditorApp editor;
    editor.state().previewTexture = {.index = 1, .generation = 1};
    runFrames(editor, 12);  // the Scene panel comes in front of a default layout
    ASSERT_EQ(editor.state().previews.size(), 1U);
    ASSERT_TRUE(editor.state().previews.contains(0));
    const glm::vec3 start = editor.state().previews.at(0).view3D->position;
    const glm::vec2 onPicture{400.0F, 250.0F};
    const glm::vec2 onHierarchy{60.0F, 300.0F};
    // The middle button pressed in another panel is that panel's, over the picture too.
    EXPECT_EQ(cameraAfterDrag(editor, MouseButton::kMiddle, onHierarchy, {20.0F, 40.0F}), start);
    EXPECT_EQ(cameraAfterDrag(editor, MouseButton::kMiddle, onHierarchy, onPicture - onHierarchy), start);
    // One that began on the picture goes on outside it.
    const glm::vec3 panned = cameraAfterDrag(editor, MouseButton::kMiddle, onPicture, {30.0F, 0.0F});
    EXPECT_NE(panned, start);
    EXPECT_NE(cameraAfterDrag(editor, MouseButton::kMiddle, onPicture, onHierarchy - onPicture), panned);
}

TEST(EditorPlugin, GivesTheGameTheMouseOverItsPanelInTheScenePixels) {
    EditorApp editor;
    editor.state().sceneTexture = {.index = 1, .generation = 1};
    runFrames(editor, kLayoutFrames);  // Lays the panels out and asks for the scene.
    // The scene is what the panel asked for, so the game sees one pixel for each pixel of the screen.
    editor.state().sceneSize = *editor.state().sceneSizeRequests.back();
    // The panel is under the mouse once a frame has seen the mouse there.
    editor.state().frames.push_back({event::MouseMoved{.position = {400.0F, 200.0F}}});
    editor.app().runFrame();
    editor.state().frames.push_back({event::MouseMoved{.position = {410.0F, 210.0F}, .delta = {10.0F, 10.0F}}});
    editor.app().runFrame();
    aylo::ecs::EventCursor cursor;
    const auto moves = editor.app().getWorld().getEvents().read<event::MouseMoved>(cursor);
    ASSERT_EQ(moves.size(), 1U);
    const glm::vec2 position = moves.begin()->position;
    const glm::uvec2 scene = *editor.state().sceneSize;
    EXPECT_GE(position.x, 0.0F);
    EXPECT_GE(position.y, 0.0F);
    EXPECT_LE(position.x, static_cast<float>(scene.x));
    EXPECT_LE(position.y, static_cast<float>(scene.y));
    EXPECT_EQ(moves.begin()->delta, glm::vec2(10.0F, 10.0F));
}

TEST(EditorPlugin, ARebuiltEditorOpensWhatThePreviousOneEdited) {
    const std::filesystem::path assets = std::filesystem::temp_directory_path() / "aylo-editor-rebuild" / "assets";
    std::filesystem::create_directories(assets / "scenes");
    std::ofstream{assets / "scenes" / "level.scene"} << "[capsule format=1]\n[node path=\".\"]\n[node path=\"Crate\"]\n"
                                                        "[node path=\"Crate/Lid\"]\n";
    const auto session = std::make_shared<aylo::editor::EditorSession>(false);
    const auto options = [&](std::string scene) {
        return aylo::editor::EditorOptions{.layoutFile = std::filesystem::path{},
                                           .scene = std::move(scene),
                                           .captureOutput = false,
                                           .session = session};
    };
    {
        EditorApp first{options("scenes/level.scene"), assets};
        first.app().runFrame();
        ASSERT_TRUE(session->kept.has_value());
        EXPECT_EQ(session->kept->scene, "scenes/level.scene");
        EXPECT_EQ(session->kept->selection.nodes, (std::vector<std::string>{"."}));
    }
    // What the first editor would have kept after a change: a Barrel not saved, the lid and a node since gone selected.
    session->kept->unsaved = {aylo::editor::scene::KeptCapsule{
        .path = "scenes/level.scene",
        .text = "[capsule format=1]\n[node path=\".\"]\n[node path=\"Crate\"]\n[node path=\"Crate/Lid\"]\n"
                "[node path=\"Barrel\"]\n"}};
    session->kept->selection = {.capsule = "scenes/level.scene", .nodes = {"Crate/Lid", "Gone"}};
    session->kept->camera.distance = 3.0F;

    // A reload: the settings still name a scene to start on, and the session's is opened, for good.
    EditorApp second{options("scenes/level.scene"), assets};
    second.app().runFrame();
    second.app().runFrame();
    EXPECT_EQ(session->kept->scene, "scenes/level.scene");
    EXPECT_EQ(session->kept->selection.nodes, (std::vector<std::string>{"Crate/Lid"}));
    EXPECT_FLOAT_EQ(session->kept->camera.distance, 3.0F);
    ASSERT_EQ(session->kept->unsaved.size(), 1U);
    EXPECT_NE(session->kept->unsaved.front().text.find("Barrel"), std::string::npos);
    const auto* capsules = second.app().getWorld().getResources().get<aylo::plugins::capsule::Capsules>();
    ASSERT_NE(capsules->find("scenes/level.scene"), nullptr);
    EXPECT_EQ(capsules->find("scenes/level.scene")->getNodes().size(), 4U);

    std::error_code error;
    std::filesystem::remove_all(assets.parent_path(), error);
}

TEST(EditorPlugin, StartsEditingWithTheGameplayPaused) {
    EditorApp editor;
    EXPECT_TRUE(editor.app().getSchedules().isPaused());
}

namespace {
/// @brief Presses Play, wherever the toolbar shows it: clicks along the bar until the gameplay runs.
/// @return Whether it was found.
bool clickPlay(EditorApp& editor) {
    constexpr float kBarY = 16.0F;
    constexpr float kStep = 12.0F;
    for (float x = kStep; x < 800.0F; x += kStep) {
        editor.state().frames.push_back({event::MouseMoved{.position = {x, kBarY}}});
        runFrames(editor, 2);  // a button is under the mouse once a frame has seen the mouse there
        editor.state().frames.push_back({event::MouseButtonPressed{.button = MouseButton::kLeft}});
        editor.app().runFrame();
        editor.state().frames.push_back({event::MouseButtonReleased{.button = MouseButton::kLeft}});
        runFrames(editor, 2);
        if (!editor.app().getSchedules().isPaused()) {
            return true;
        }
    }
    return false;
}
}  // namespace

TEST(EditorPlugin, PlayPutsTheGameInFrontAndGivesItTheKeyboard) {
    EditorApp editor;
    editor.state().sceneTexture = {.index = 1, .generation = 1};
    runFrames(editor, 12);  // the Scene panel comes in front of a default layout
    Event before = event::KeyPressed{.key = Key::kA};
    EXPECT_FALSE(editor.filter(before));
    ASSERT_TRUE(clickPlay(editor));
    runFrames(editor, kLayoutFrames);
    Event after = event::KeyPressed{.key = Key::kA};
    EXPECT_TRUE(editor.filter(after));
}
