/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorObjectTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "FakeAudioDevice.hpp"
#include "FakeBackend.hpp"
#include "SkinnedModels.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/change/Mut.hpp"
#include "aylo/ecs/component/ComponentInfo.hpp"
#include "aylo/ecs/hierarchy/Disabled.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/system/Side.hpp"
#include "aylo/ecs/type/Field.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "editor/EditorSession.hpp"
#include "editor/EditorState.hpp"
#include "editor/panels/AssetKind.hpp"
#include "editor/panels/AssetRenaming.hpp"
#include "editor/panels/FieldEditor.hpp"
#include "editor/panels/MaterialDrop.hpp"
#include "editor/panels/Panels.hpp"
#include "editor/panels/SceneActions.hpp"
#include "editor/scene/CameraCheck.hpp"
#include "editor/scene/Instance.hpp"
#include "editor/scene/ObjectTemplates.hpp"
#include "editor/scene/Picking.hpp"
#include "editor/scene/SceneCamera.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimGraph.hpp"
#include "plugins/animation/AnimGraphAssets.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/animation/Animator.hpp"
#include "plugins/animation/Bone.hpp"
#include "plugins/audio/AudioPlugin.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsulePlugin.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/NodeReference.hpp"
#include "plugins/graphics/Camera.hpp"
#include "plugins/mesh/MeshPlugin.hpp"
#include "plugins/mesh/MeshRenderer.hpp"
#include "plugins/physics/Collider3D.hpp"
#include "plugins/physics/Joint3D.hpp"
#include "plugins/physics/PhysicsPlugin.hpp"
#include "plugins/physics/RigidBody.hpp"
#include "plugins/shape/ShapeRenderer.hpp"
#include "plugins/sprite/SpriteRenderer.hpp"
#include "plugins/transform/Transform.hpp"
#include "plugins/ui/UiComponents.hpp"
#include "plugins/ui/UiPlugin.hpp"

namespace {
namespace capsule = aylo::plugins::capsule;
namespace panels = aylo::editor::panels;
namespace scene = aylo::editor::scene;
using aylo::plugins::mesh::MeshRenderer;
using aylo::plugins::transform::Transform2D;
using aylo::plugins::transform::Transform3D;

/// @brief An App with every plugin the objects use over a game folder of its own, and an editor on an empty scene.
class EditorObjectTest : public ::testing::Test {
  protected:
    void SetUp() override {
        std::filesystem::remove_all(_game);
        std::filesystem::create_directories(assets());
        build();
        ASSERT_EQ(scene::createCapsuleFile(app->getWorld(), assets(), "level.scene"), std::nullopt);
        panels::openScene(*editor, "level.scene");
        ASSERT_TRUE(editor->scene) << editor->status;
        endStep();
    }

    void TearDown() override {
        editor.reset();
        std::error_code error;
        std::filesystem::remove_all(_game, error);
    }

    [[nodiscard]] std::filesystem::path assets() const { return _game / "assets"; }

    /// @brief Writes an empty file of the assets.
    void touch(const std::string& path) const {
        std::filesystem::create_directories((assets() / path).parent_path());
        std::ofstream{assets() / path} << "";
    }

    /// @return The scene edited.
    const capsule::Capsule& level() { return *panels::editedCapsule(*editor); }
    /// @return Its node at @p path.
    const capsule::CapsuleNode& node(std::string_view path) {
        const std::optional<std::uint32_t> index = level().findNode(path);
        EXPECT_TRUE(index) << path;
        return level().getNodes()[index.value_or(0)];
    }
    /// @return The object named @p name in @p group.
    static const scene::ObjectTemplate& object(std::string_view group, std::string_view name) {
        return *std::ranges::find_if(scene::getObjectTemplates(), [&](const scene::ObjectTemplate& candidate) {
            return candidate.group == group && candidate.name == name;
        });
    }
    /// @return The paths of the nodes of the scene, in order.
    std::vector<std::string> paths() {
        std::vector<std::string> all;
        for (std::size_t index = 0; index < level().getNodes().size(); ++index) {
            all.push_back(level().getNodePath(index));
        }
        return all;
    }
    /// @brief Ends the step of the history, as the editor does each frame.
    void endStep() { static_cast<void>(editor->history.endStep(level(), components())); }
    aylo::ecs::Components& components() { return app->getWorld().getComponents(); }

    std::optional<aylo::ecs::App> app;
    std::unique_ptr<aylo::editor::EditorState> editor;

  private:
    void build() {
        app.emplace(aylo::ecs::RunMode::kStandalone);
        app->insertResource(aylo::plugins::AssetDirectory{.path = assets()});
        const auto state = std::make_shared<aylo::test::plugins::FakeBackendState>();
        aylo::test::plugins::addDrawingPlugins(*app, aylo::test::plugins::makeFakeRegistry(state),
                                               aylo::test::plugins::makeFakeSettings());
        app->addPlugin(capsule::CapsulePlugin{});
        app->addPlugin(aylo::plugins::animation::AnimationPlugin{});
        app->addPlugin(aylo::plugins::mesh::MeshPlugin{});
        app->addPlugin(aylo::plugins::ui::UiPlugin{});
        app->addPlugin(aylo::plugins::physics::PhysicsPlugin{});
        app->addPlugin(aylo::plugins::audio::AudioPlugin{
            aylo::test::plugins::makeFakeAudioRegistry(std::make_shared<aylo::test::plugins::FakeAudioState>()),
            aylo::test::plugins::makeFakeAudioSettings()});
        app->finishPlugins();
        editor = std::make_unique<aylo::editor::EditorState>(*app, std::filesystem::path{},
                                                             std::make_shared<aylo::editor::EditorSession>(false));
    }

    const std::filesystem::path _game{
        std::filesystem::temp_directory_path() /
        ("aylo-editor-objects-" + std::string{::testing::UnitTest::GetInstance()->current_test_info()->name()})};
};

TEST_F(EditorObjectTest, EveryObjectOfTheMenuIsMade) {
    touch("fonts/a.png");
    std::ofstream{assets() / "fonts/a.json"} << R"({"metrics": {}, "glyphs": []})";
    touch("hero.png");
    touch("smoke.particles");
    editor->objectAssets = scene::findObjectAssets(assets());
    EXPECT_EQ(editor->objectAssets.font, "fonts/a.json");
    EXPECT_EQ(editor->objectAssets.image, "hero.png");
    EXPECT_EQ(editor->objectAssets.effect, "smoke.particles");
    auto capsules = app->getWorld().getResources().getMut<capsule::Capsules>();
    for (const scene::ObjectTemplate& candidate : scene::getObjectTemplates()) {
        SCOPED_TRACE(candidate.name);
        ASSERT_EQ(scene::whyUnavailable(candidate, components(), editor->objectAssets), std::nullopt);
        const capsule::Capsule made =
            scene::makeObject(candidate, components(), *capsules, editor->objectAssets);  // throws on a wrong field
        ASSERT_GT(made.getNodes().size(), 1U);
        EXPECT_NE(made.getNodes()[1].side, aylo::ecs::Side::kServer);  // the players see it, or hear it
    }
}

TEST_F(EditorObjectTest, AnObjectWithoutItsAssetSaysWhatToAdd) {
    const std::optional<std::string> reason = scene::whyUnavailable(object("2D object", "Text"), components(), {});
    ASSERT_TRUE(reason);
    EXPECT_NE(reason->find("no font"), std::string::npos);
}

TEST_F(EditorObjectTest, AnObjectWithoutItsPluginNamesIt) {
    aylo::ecs::App bare;
    bare.addPlugin(capsule::CapsulePlugin{});
    const auto& known = bare.getWorld().getComponents();
    const std::optional<std::string> cube = scene::whyUnavailable(object("3D object", "Cube"), known, {});
    ASSERT_TRUE(cube);
    EXPECT_NE(cube->find("engine.settings.plugins"), std::string::npos) << *cube;
    const std::optional<std::string> button = scene::whyUnavailable(object("UI", "Slider"), known, {});
    ASSERT_TRUE(button);
    EXPECT_NE(button->find("aylo.Ui:"), std::string::npos) << *button;
}

TEST_F(EditorObjectTest, CreatesACubeWhereTheSceneCameraLooks) {
    editor->sceneCamera.pivot = {4.0F, 1.0F, 2.0F};
    panels::createObject(*editor, object("3D object", "Cube"), 0);
    EXPECT_EQ(paths(), (std::vector<std::string>{".", "Cube"}));
    EXPECT_EQ(node("Cube").values.get<Transform3D>(components())->position, (glm::vec3{4.0F, 1.0F, 2.0F}));
    EXPECT_NE(node("Cube").values.get<MeshRenderer>(components()), nullptr);
    EXPECT_NE(node("Cube").values.get<aylo::plugins::physics::Collider3D>(components()), nullptr);
    EXPECT_EQ(editor->selectedNode, 1U);
    ASSERT_TRUE(editor->renaming);
    EXPECT_STREQ(editor->renaming->text.data(), "Cube");
    EXPECT_TRUE(editor->isEditedUnsaved());

    panels::undoEdit(*editor);  // one step
    EXPECT_EQ(paths(), (std::vector<std::string>{"."}));
}

TEST_F(EditorObjectTest, PutsUiObjectsInOneCanvas) {
    panels::createObject(*editor, object("UI", "Panel"), 0);
    panels::createObject(*editor, object("UI", "Slider"), 0);
    EXPECT_EQ(paths(), (std::vector<std::string>{".", "Canvas", "Canvas/Panel", "Canvas/Slider"}));
    panels::createObject(*editor, object("UI", "Toggle"), 2);
    EXPECT_EQ(paths(),
              (std::vector<std::string>{".", "Canvas", "Canvas/Panel", "Canvas/Panel/Toggle", "Canvas/Slider"}));
}

TEST_F(EditorObjectTest, AnEmptyNodeHasTheTransformOfTheWorldShownAndTheSideOfItsParent) {
    panels::createEmpty(*editor, 0);
    EXPECT_NE(node("Node").values.get<Transform3D>(components()), nullptr);
    EXPECT_EQ(node("Node").side, aylo::ecs::Side::kBoth);
    editor->sceneCamera.mode = scene::SceneMode::k2D;
    panels::createObject(*editor, object("2D object", "Circle"), 0);
    panels::createEmpty(*editor, *level().findNode("Circle"));
    EXPECT_NE(node("Circle/Node").values.get<Transform2D>(components()), nullptr);
    EXPECT_EQ(node("Circle/Node").side, aylo::ecs::Side::kClient);
}

TEST_F(EditorObjectTest, AnObjectMadeInAnActorShownAloneGoesWhereItsTabLooks) {
    ASSERT_EQ(scene::createCapsuleFile(app->getWorld(), assets(), "lamp.actor"), std::nullopt);
    panels::openPrefab(*editor, "lamp.actor");
    ASSERT_TRUE(editor->prefab) << editor->status;
    app->runFrame();  // its places
    editor->actorViews[editor->prefab->capsule].camera.pivot = scene::kIsolatedOrigin3D + glm::vec3{0.0F, 2.0F, 1.0F};
    panels::createObject(*editor, object("3D object", "Cube"), 0);
    EXPECT_EQ(level().getPath(), "lamp.actor");
    EXPECT_EQ(node("Cube").values.get<Transform3D>(components())->position, (glm::vec3{0.0F, 2.0F, 1.0F}));
}

TEST_F(EditorObjectTest, GoingBackToTheSceneKeepsTheTabOfTheActor) {
    ASSERT_EQ(scene::createCapsuleFile(app->getWorld(), assets(), "lamp.actor"), std::nullopt);
    panels::openPrefab(*editor, "lamp.actor");
    ASSERT_TRUE(editor->prefab) << editor->status;
    panels::editScene(*editor);
    EXPECT_FALSE(editor->prefab);
    EXPECT_EQ(level().getPath(), "level.scene");
    EXPECT_EQ(editor->actors.size(), 1U);
    EXPECT_EQ(editor->status, "Editing level.scene");
    panels::editScene(*editor);  // it is the scene already: nothing to do
    EXPECT_EQ(level().getPath(), "level.scene");
}

TEST_F(EditorObjectTest, RenamingAFileFollowsItInTheSceneThatIsNotSaved) {
    touch("props/crate.glb");
    panels::placeAsset(*editor, "props/crate.glb", {}, {.at3D = glm::vec3{1.0F, 0.0F, 0.0F}}, scene::ObjectWorld::k3D);
    ASSERT_TRUE(editor->isEditedUnsaved());
    ASSERT_TRUE(panels::renameAsset(*editor, aylo::editor::AssetRoot::kAssets, "props/crate.glb", "box"))
        << editor->status;
    EXPECT_TRUE(std::filesystem::exists(assets() / "props/box.glb"));
    EXPECT_FALSE(std::filesystem::exists(assets() / "props/crate.glb"));
    EXPECT_TRUE(editor->isEditedUnsaved());
    EXPECT_EQ(level().getPath(), "level.scene");
    EXPECT_EQ(node("crate").values.get<MeshRenderer>(components())->mesh,
              aylo::core::asset::AssetId::fromPath("props/box.glb"));
}

TEST_F(EditorObjectTest, RenamingAFileTheSceneDoesNotNameKeepsItsChangesAndItsUndo) {
    touch("props/other.glb");
    panels::createEmpty(*editor, 0);
    endStep();
    ASSERT_TRUE(panels::renameAsset(*editor, aylo::editor::AssetRoot::kAssets, "props/other.glb", "tree"))
        << editor->status;
    for (int frame = 0; frame < 3; ++frame) {
        app->runFrame();
        endStep();
    }
    EXPECT_TRUE(editor->isEditedUnsaved());
    EXPECT_TRUE(level().findNode("Node"));
    panels::undoEdit(*editor);
    EXPECT_FALSE(level().findNode("Node"));
}

TEST_F(EditorObjectTest, ARenamedFileIsNoLongerAskedFor) {
    touch("props/crate.glb");
    panels::placeAsset(*editor, "props/crate.glb", {}, {.at3D = glm::vec3{0.0F}}, scene::ObjectWorld::k3D);
    endStep();
    ASSERT_TRUE(panels::renameAsset(*editor, aylo::editor::AssetRoot::kAssets, "props", "things")) << editor->status;
    for (int frame = 0; frame < 3; ++frame) {
        app->runFrame();
        endStep();
    }
    EXPECT_TRUE(editor->isEditedUnsaved());
    const auto* capsules = app->getWorld().getResources().get<capsule::Capsules>();
    EXPECT_EQ(capsules->findAssetPath(aylo::core::asset::AssetId::fromPath("props/crate.glb")), nullptr);
    EXPECT_EQ(node("crate").values.get<MeshRenderer>(components())->mesh,
              aylo::core::asset::AssetId::fromPath("things/crate.glb"));
}

TEST_F(EditorObjectTest, RenamingTheSceneKeepsItOpenWithItsChanges) {
    panels::createEmpty(*editor, 0);
    ASSERT_TRUE(panels::renameAsset(*editor, aylo::editor::AssetRoot::kAssets, "level.scene", "town.scene"))
        << editor->status;
    ASSERT_TRUE(editor->scene);
    EXPECT_EQ(level().getPath(), "town.scene");
    EXPECT_TRUE(editor->isEditedUnsaved());
    EXPECT_TRUE(level().findNode("Node"));
}

TEST_F(EditorObjectTest, AFileMovedToAFolderIsFollowedByTheSceneAndTheScripts) {
    touch("props/crate.glb");
    touch("models/old/readme.txt");
    std::filesystem::create_directories(assets().parent_path() / "scripts");
    std::ofstream{assets().parent_path() / "scripts/main.luau"}
        << R"(local a = "props/crate.glb" local b = "crate.glb")";
    panels::placeAsset(*editor, "props/crate.glb", {}, {.at3D = glm::vec3{0.0F}}, scene::ObjectWorld::k3D);

    EXPECT_EQ(panels::moveAssets(*editor, aylo::editor::AssetRoot::kAssets, {"props/crate.glb"}, "models/old"), 1U)
        << editor->status;
    EXPECT_TRUE(std::filesystem::exists(assets() / "models/old/crate.glb"));
    EXPECT_TRUE(editor->status.starts_with("Moved props/crate.glb to models/old/crate.glb")) << editor->status;
    EXPECT_EQ(node("crate").values.get<MeshRenderer>(components())->mesh,
              aylo::core::asset::AssetId::fromPath("models/old/crate.glb"));
    std::ifstream script{assets().parent_path() / "scripts/main.luau"};
    EXPECT_EQ((std::string{std::istreambuf_iterator<char>{script}, {}}),
              R"(local a = "models/old/crate.glb" local b = "crate.glb")");
}

TEST_F(EditorObjectTest, SeveralFilesAreMovedAndAFolderTakesWhatItHolds) {
    touch("props/a.png");
    touch("props/b.png");
    touch("c.png");
    std::filesystem::create_directories(assets() / "all");
    const auto move = [&](const std::vector<std::string>& paths, const std::string& folder) {
        return panels::moveAssets(*editor, aylo::editor::AssetRoot::kAssets, paths, folder);
    };
    EXPECT_EQ(move({"props/a.png", "props", "c.png"}, "all"), 2U) << editor->status;
    EXPECT_TRUE(std::filesystem::exists(assets() / "all/props/a.png"));
    EXPECT_TRUE(std::filesystem::exists(assets() / "all/c.png"));
    EXPECT_EQ(move({"all/props/b.png"}, ""), 1U) << editor->status;
    EXPECT_TRUE(std::filesystem::exists(assets() / "b.png"));

    // Nowhere to go: where it is, or in itself. And never over another file.
    EXPECT_EQ(move({"all"}, "all/props"), 0U);
    EXPECT_EQ(move({"b.png"}, ""), 0U);
    touch("all/b.png");
    EXPECT_EQ(move({"b.png"}, "all"), 0U);
    EXPECT_EQ(editor->status, "b.png exists already");
    EXPECT_TRUE(std::filesystem::exists(assets() / "b.png"));
}

TEST_F(EditorObjectTest, SeveralFilesAreDeletedAndWhatTheEditorHadOpenIsClosed) {
    touch("a.png");
    touch("props/b.png");
    ASSERT_EQ(scene::createCapsuleFile(app->getWorld(), assets(), "props/crate.actor"), std::nullopt);
    panels::openPrefab(*editor, "props/crate.actor");
    ASSERT_EQ(editor->actors.size(), 1U) << editor->status;

    EXPECT_EQ(panels::deleteAssets(*editor, aylo::editor::AssetRoot::kAssets, {"a.png", "props"}), 2U);
    EXPECT_FALSE(std::filesystem::exists(assets() / "a.png"));
    EXPECT_FALSE(std::filesystem::exists(assets() / "props"));
    EXPECT_TRUE(editor->actors.empty());
    EXPECT_TRUE(std::filesystem::exists(assets() / "level.scene"));
}

TEST_F(EditorObjectTest, ACharacterSelectedOpensInTheAnimationPanels) {
    namespace anim = aylo::editor::anim;
    const auto write = [&](const char* path, std::string_view text) {
        std::filesystem::create_directories((assets() / path).parent_path());
        std::ofstream{assets() / path, std::ios::binary} << text;
    };
    const auto model = aylo::test::plugins::bytesOf(aylo::test::plugins::kRootWalkGlb);
    write("models/walker.glb", std::string{reinterpret_cast<const char*>(model.data()), model.size()});
    write("hero.animgraph", "[state name=\"walk\" clip=\"Walk\"]\n");
    write("other.animgraph", "[state name=\"idle\"]\n");
    write("hero.actor", R"([capsule format=1]
[node path="."]
aylo.Transform3D = {}
[node path="Body"]
aylo.Transform3D = {}
aylo.Animator = { skeleton="models/walker.glb", graph="hero.animgraph" }
)");
    const std::string file = "hero.actor";
    ASSERT_EQ(scene::readFiles(app->getWorld(), std::span{&file, 1}), std::vector<std::string>{});
    panels::placeAsset(*editor, file, {}, {.at3D = glm::vec3{0.0F}}, scene::ObjectWorld::k3D);
    panels::createObject(*editor, object("3D object", "Cube"), 0);
    app->runFrame();
    ASSERT_EQ(paths(), (std::vector<std::string>{".", "hero", "Cube"})) << editor->status;
    const auto select = [&](std::string_view path) {
        editor->selectedNode = level().findNode(path);
        panels::followInAnimator(*editor);
        panels::followInPreview(*editor);
    };
    const auto hero = aylo::core::asset::AssetId::fromPath("hero.animgraph");
    select("Cube");
    EXPECT_FALSE(editor->selectedGraph);
    EXPECT_FALSE(editor->animationPreview);

    select("hero");  // its animator is on a node of the actor
    EXPECT_EQ(editor->selectedGraph, std::optional{hero});
    ASSERT_TRUE(editor->animationPreview) << editor->animationMessage;
    EXPECT_EQ(editor->animationPreview->source, "hero.actor");
    EXPECT_TRUE(anim::runsGraph(app->getWorld(), *editor->animationPreview, hero));

    // What is opened by hand stays, until a character is selected again; a graph only Save keeps is not left.
    panels::openAnimGraph(*editor, "other.animgraph");
    select("hero");
    const auto other = aylo::core::asset::AssetId::fromPath("other.animgraph");
    EXPECT_EQ(editor->selectedGraph, std::optional{other});
    select("Cube");
    EXPECT_TRUE(editor->animationPreview) << "nothing to show in its place";
    editor->autoSaveGraphs = false;
    editor->markGraphChanged(other, "Add a state");
    select("hero");
    EXPECT_EQ(editor->selectedGraph, std::optional{other});
    editor->unsavedGraphs.clear();
    select("hero");
    EXPECT_EQ(editor->selectedGraph, std::optional{hero});
}

TEST_F(EditorObjectTest, AGraphChangedIsSavedOnceNothingChangesForAMoment) {
    using aylo::plugins::animation::AnimGraphAssets;
    std::ofstream{assets() / "hero.animgraph"} << "[state name=\"idle\"]\n";
    panels::openAnimGraph(*editor, "hero.animgraph");
    ASSERT_TRUE(editor->selectedGraph) << editor->status;
    const auto id = *editor->selectedGraph;
    const auto rename = [&](const char* name) {
        auto graphs = app->getWorld().getResources().getMut<AnimGraphAssets>();
        aylo::plugins::animation::AnimGraph edited = *graphs->read(id)->graph;
        edited.states.front().name = name;
        graphs->replace(id, std::move(edited));
        editor->markGraphChanged(id, "Rename a state");
    };
    const auto fileHas = [&](std::string_view text) {
        std::ifstream file{assets() / "hero.animgraph"};
        return std::string{std::istreambuf_iterator<char>{file}, {}}.contains(text);
    };
    rename("rest");
    panels::autoSaveGraphs(*editor);
    EXPECT_FALSE(fileHas("rest")) << "it may still be changing";
    *editor->graphChangedAt -= std::chrono::seconds{1};
    panels::autoSaveGraphs(*editor);
    EXPECT_TRUE(fileHas("rest"));
    EXPECT_TRUE(editor->unsavedGraphs.empty());
    EXPECT_FALSE(editor->graphChangedAt);

    rename("wait");
    EXPECT_TRUE(panels::saveChangedGraphs(*editor)) << "before Play: at once";
    EXPECT_TRUE(fileHas("wait"));

    editor->autoSaveGraphs = false;
    rename("walk");
    *editor->graphChangedAt -= std::chrono::seconds{1};
    panels::autoSaveGraphs(*editor);
    EXPECT_FALSE(panels::saveChangedGraphs(*editor));
    EXPECT_FALSE(fileHas("walk"));
    EXPECT_EQ(editor->unsavedGraphs.size(), 1U);
}

TEST_F(EditorObjectTest, ARenameNeverReplacesAnotherFile) {
    touch("a.png");
    touch("b.png");
    EXPECT_FALSE(panels::renameAsset(*editor, aylo::editor::AssetRoot::kAssets, "a.png", "b"));
    EXPECT_EQ(editor->status, "b.png exists already");
    EXPECT_FALSE(panels::renameAsset(*editor, aylo::editor::AssetRoot::kAssets, "a.png", "../b"));
    EXPECT_TRUE(std::filesystem::exists(assets() / "a.png"));
}

TEST_F(EditorObjectTest, ANewCapsuleIsInTheWorldTheSceneShows) {
    ASSERT_EQ(scene::createCapsuleFile(app->getWorld(), assets(), "a.actor", scene::SceneMode::k3D), std::nullopt);
    ASSERT_EQ(scene::createCapsuleFile(app->getWorld(), assets(), "b.actor", scene::SceneMode::k2D), std::nullopt);
    const auto* capsules = app->getWorld().getResources().get<capsule::Capsules>();
    EXPECT_NE(capsules->find("a.actor")->getNodes().front().values.get<Transform3D>(components()), nullptr);
    EXPECT_NE(capsules->find("b.actor")->getNodes().front().values.get<Transform2D>(components()), nullptr);
}

TEST_F(EditorObjectTest, AFileDroppedOnTheRootOfAnActorIsAtItsOrigin) {
    ASSERT_EQ(scene::createCapsuleFile(app->getWorld(), assets(), "lamp.actor"), std::nullopt);
    panels::openPrefab(*editor, "lamp.actor");
    ASSERT_TRUE(editor->prefab) << editor->status;
    app->runFrame();
    // What a drop in the Hierarchy asks: the origin of the parent, not where the camera of the tab looks.
    panels::placeAsset(*editor, "props/crate.glb", {}, {.at2D = glm::vec2{0.0F}, .at3D = glm::vec3{0.0F}});
    EXPECT_EQ(node("crate").values.get<Transform3D>(components())->position, glm::vec3{0.0F});
}

TEST_F(EditorObjectTest, PlacesAModelWhereItIsDropped) {
    panels::placeAsset(*editor, "props/crate.glb", {}, {.at3D = glm::vec3{1.0F, 0.0F, -2.0F}}, scene::ObjectWorld::k3D);
    EXPECT_EQ(node("crate").values.get<Transform3D>(components())->position, (glm::vec3{1.0F, 0.0F, -2.0F}));
    const auto mesh = node("crate").values.get<MeshRenderer>(components())->mesh;
    EXPECT_EQ(mesh, aylo::core::asset::AssetId::fromPath("props/crate.glb"));
    EXPECT_EQ(*app->getWorld().getResources().get<capsule::Capsules>()->findAssetPath(mesh), "props/crate.glb");
}

TEST_F(EditorObjectTest, AnImageIsASpriteInTheWorldAndAnImageInTheInterface) {
    panels::placeAsset(*editor, "hero.png", {}, {.at2D = glm::vec2{10.0F, 20.0F}}, scene::ObjectWorld::k2D);
    EXPECT_EQ(node("hero").values.get<Transform2D>(components())->position, (glm::vec2{10.0F, 20.0F}));
    EXPECT_NE(node("hero").values.get<aylo::plugins::sprite::SpriteRenderer>(components()), nullptr);
    panels::createObject(*editor, object("UI", "Panel"), 0);
    panels::placeAsset(*editor, "hero.png", {.parent = *level().findNode("Canvas/Panel")});
    EXPECT_NE(node("Canvas/Panel/hero").values.get<aylo::plugins::ui::UiImage>(components()), nullptr);
}

TEST_F(EditorObjectTest, RefusesAFileThatIsNoObjectAndSaysWhy) {
    panels::placeAsset(*editor, "notes.txt", {});
    EXPECT_NE(editor->status.find("cannot be placed"), std::string::npos);
    panels::placeAsset(*editor, "hero.png", {}, {.at3D = glm::vec3{0.0F}}, scene::ObjectWorld::k3D);
    EXPECT_NE(editor->status.find("2D"), std::string::npos);
    panels::placeAsset(*editor, "gold.material", {});
    EXPECT_NE(editor->status.find("MeshRenderer"), std::string::npos);
    EXPECT_EQ(paths(), (std::vector<std::string>{"."}));
    EXPECT_FALSE(editor->isEditedUnsaved());
}

TEST_F(EditorObjectTest, AMaterialGoesToTheModelItIsDroppedOn) {
    panels::createObject(*editor, object("3D object", "Sphere"), 0);
    panels::placeAsset(*editor, "gold.material", {.parent = 1});
    EXPECT_EQ(node("Sphere").values.get<MeshRenderer>(components())->material,
              aylo::core::asset::AssetId::fromPath("gold.material"));
}

TEST_F(EditorObjectTest, PlacesAFileBetweenTwoNodes) {
    panels::createEmpty(*editor, 0);
    panels::createEmpty(*editor, 0);
    panels::placeAsset(*editor, "crate.glb", {.parent = 0, .before = 2U});
    EXPECT_EQ(paths(), (std::vector<std::string>{".", "Node", "crate", "Node2"}));
    EXPECT_EQ(editor->selectedNode, 2U);
}

TEST_F(EditorObjectTest, CutsCopiesAndPastesTheSelection) {
    panels::createObject(*editor, object("3D object", "Cube"), 0);
    panels::createEmpty(*editor, 1);
    editor->selectNodes(std::vector<std::uint32_t>{1});
    panels::cutSelection(*editor);
    EXPECT_EQ(paths(), (std::vector<std::string>{"."}));
    panels::pasteCopied(*editor);
    panels::pasteCopied(*editor);  // beside the node selected: the one just pasted
    EXPECT_EQ(paths(), (std::vector<std::string>{".", "Cube", "Cube/Node", "Cube2", "Cube2/Node"}));
    panels::pasteCopied(*editor, 1);
    EXPECT_EQ(paths().at(3), "Cube/Cube");
}

TEST_F(EditorObjectTest, MovesTheSelectionTogetherAndUndoesItInOneStep) {
    for (int count = 0; count < 3; ++count) {
        panels::createEmpty(*editor, 0);
    }
    endStep();
    panels::moveNodes(*editor, {3, 2}, {.parent = 1});
    EXPECT_EQ(paths(), (std::vector<std::string>{".", "Node", "Node/Node2", "Node/Node3"}));
    EXPECT_EQ(editor->getSelectedNodes(), (std::vector<std::uint32_t>{2, 3}));
    panels::moveNodes(*editor, {1}, {.parent = 2});
    EXPECT_NE(editor->status.find("inside itself"), std::string::npos);
    panels::undoEdit(*editor);
    EXPECT_EQ(paths(), (std::vector<std::string>{".", "Node", "Node2", "Node3"}));
}

TEST_F(EditorObjectTest, RenamesOrSaysWhyNot) {
    panels::createEmpty(*editor, 0);
    panels::createEmpty(*editor, 0);
    panels::renameNode(*editor, 1, "Player");
    EXPECT_EQ(paths().at(1), "Player");
    panels::renameNode(*editor, 2, "Player");
    EXPECT_NE(editor->status.find("named 'Player'"), std::string::npos);
    panels::renameNode(*editor, 2, "a/b");
    EXPECT_NE(editor->status.find("cannot name"), std::string::npos);
    EXPECT_EQ(paths().at(2), "Node2");
}

TEST_F(EditorObjectTest, SavesANodeAsACapsuleAndUndoesItWithoutTheFile) {
    panels::createObject(*editor, object("3D object", "Cube"), 0);
    panels::createEmpty(*editor, 1);
    endStep();
    EXPECT_EQ(panels::freeCapsulePath(*editor, "props", "Cube"), "props/Cube.capsule");
    ASSERT_TRUE(panels::saveAsCapsule(*editor, 1, "props/Cube.capsule")) << editor->status;
    EXPECT_EQ(paths(), (std::vector<std::string>{".", "Cube"}));
    ASSERT_TRUE(node("Cube").instance);
    EXPECT_TRUE(std::filesystem::exists(assets() / "props/Cube.capsule"));
    EXPECT_EQ(panels::freeCapsulePath(*editor, "props", "Cube"), "props/Cube2.capsule");
    const auto* saved = app->getWorld().getResources().get<capsule::Capsules>()->find("props/Cube.capsule");
    ASSERT_NE(saved, nullptr);
    EXPECT_EQ(saved->getNodes().size(), 2U);

    panels::undoEdit(*editor);
    EXPECT_EQ(paths(), (std::vector<std::string>{".", "Cube", "Cube/Node"}));
    EXPECT_FALSE(node("Cube").instance);
    EXPECT_TRUE(std::filesystem::exists(assets() / "props/Cube.capsule"));
}

TEST_F(EditorObjectTest, DoesNothingWhilePlaying) {
    editor->play.play(*app);
    panels::createObject(*editor, object("3D object", "Cube"), 0);
    panels::placeAsset(*editor, "crate.glb", {});
    static_cast<void>(editor->play.stop(*app, editor->scene));
    EXPECT_EQ(paths(), (std::vector<std::string>{"."}));
}

TEST_F(EditorObjectTest, TellsWhenNoCameraShowsTheWorld) {
    aylo::ecs::World& world = app->getWorld();
    EXPECT_EQ(scene::checkCamera(world), scene::ViewProblem::kNothingSeen);
    const auto shape = world.spawn(Transform2D{}, aylo::plugins::shape::ShapeRenderer{});
    EXPECT_EQ(scene::checkCamera(world), scene::ViewProblem::kNone);  // the 2D world needs no camera
    static_cast<void>(world.spawn(Transform3D{}, MeshRenderer{}));
    EXPECT_EQ(scene::checkCamera(world), scene::ViewProblem::kNoCamera3D);
    const auto camera = world.spawn(Transform3D{}, aylo::plugins::graphics::Camera3D{});
    app->runFrame();  // places it
    EXPECT_EQ(scene::checkCamera(world), scene::ViewProblem::kNone);
    components().add(camera, aylo::ecs::Disabled{});
    EXPECT_EQ(scene::checkCamera(world), scene::ViewProblem::kNoCamera3D);
    static_cast<void>(shape);
}
}  // namespace

TEST_F(EditorObjectTest, TheInspectorShowsAFileUntilANodeOrASceneIsOpened) {
    editor->inspectAsset("hero.png", panels::AssetKind::kImage);
    EXPECT_EQ(editor->inspectedAsset, "hero.png");
    EXPECT_TRUE(editor->inspectedMaterial.empty());
    editor->materialUnsaved = true;
    editor->inspectAsset("paint.material", panels::AssetKind::kMaterial);
    EXPECT_EQ(editor->inspectedMaterial, "paint.material");  // edited there
    EXPECT_FALSE(editor->materialUnsaved);
    editor->materialUnsaved = true;
    editor->inspectAsset("paint.material", panels::AssetKind::kMaterial);
    EXPECT_TRUE(editor->materialUnsaved);  // the same one: nothing changes

    panels::openScene(*editor, "level.scene");
    EXPECT_TRUE(editor->inspectedAsset.empty());
    EXPECT_TRUE(editor->inspectedMaterial.empty());
}

namespace {
using aylo::plugins::physics::RigidBody;

/// @brief The scene with two instances of actors/crate.actor, the second one with its own aylo.RigidBody.
class EditorInstanceTest : public EditorObjectTest {
  protected:
    void SetUp() override {
        EditorObjectTest::SetUp();
        ASSERT_EQ(scene::createCapsuleFile(app->getWorld(), assets(), "actors/crate.actor"), std::nullopt);
        auto all = capsules();
        capsule::Capsule& made = all->edit(crateId);
        made.editNode(0).values.set(components(), RigidBody{.mass = 2.0F});
        made.editNode(0).values.set(components(), Transform3D{.position = {9.0F, 0.0F, 0.0F}});
        made.addNode("Lid", 0);
        ASSERT_EQ(scene::save(app->getWorld(), crateId, assets()), std::nullopt);
        ASSERT_TRUE(panels::changeScene(*editor, "Place", [&](capsule::Capsule& copy) {
            static_cast<void>(scene::placeInstance(copy, *all, components(), 0, "actors/crate.actor", {}));
            const auto second = scene::placeInstance(copy, *all, components(), 0, "actors/crate.actor",
                                                     {.at3D = glm::vec3{1.0F, 0.0F, 0.0F}});
            copy.editNode(second).values.set(components(), RigidBody{.mass = 5.0F});
            return std::optional{std::vector{second}};
        }));
        endStep();
    }

    [[nodiscard]] aylo::ecs::Mut<capsule::Capsules> capsules() {
        return app->getWorld().getResources().requireMut<capsule::Capsules>();
    }
    /// @return The aylo.RigidBody the crate's file gives every instance.
    float crateMass() { return capsules()->find(crateId)->getNodes()[0].values.get<RigidBody>(components())->mass; }
    aylo::ecs::ComponentId rigidBody() { return *components().find("aylo.RigidBody"); }

    const capsule::CapsuleId crateId = capsule::CapsuleId::fromPath("actors/crate.actor");
};
}  // namespace

TEST_F(EditorInstanceTest, AnInstanceHasTheComponentsOfItsCapsule) {
    const capsule::Capsules& all = *app->getWorld().getResources().get<capsule::Capsules>();
    const std::vector<aylo::ecs::ComponentId> ids = scene::inheritedComponents(all, node("crate"));
    EXPECT_NE(std::ranges::find(ids, rigidBody()), ids.end());
    const auto value = scene::inheritedValue(all, node("crate"), rigidBody());
    ASSERT_TRUE(value);
    EXPECT_EQ(value->size(), sizeof(RigidBody));
    EXPECT_FALSE(scene::inheritedValue(all, level().getNodes()[0], rigidBody()));
    // Where it is placed is not a change; its own rigid body is one.
    EXPECT_TRUE(scene::changesOf(all, node("crate")).empty());
    EXPECT_EQ(scene::changesOf(all, node("crate2")), std::vector{rigidBody()});
}

TEST_F(EditorInstanceTest, FindsTheNodesInsideAnInstance) {
    const capsule::Capsules& all = *app->getWorld().getResources().get<capsule::Capsules>();
    const auto lid = scene::findInner(all, node("crate"), std::array{1U});
    ASSERT_TRUE(lid);
    EXPECT_EQ(lid->capsule->getPath(), "actors/crate.actor");
    EXPECT_EQ(lid->capsule->getNodePath(lid->node), "Lid");
    EXPECT_FALSE(scene::findInner(all, node("crate"), std::array{7U}));
    EXPECT_FALSE(scene::findInner(all, node("crate"), std::array{1U, 1U}));  // the lid instances nothing
    EXPECT_FALSE(scene::findInner(all, node("crate"), {}));
}

TEST_F(EditorInstanceTest, ABoneIsExposedOnTheNodeThatAnimatesIt) {
    using aylo::plugins::animation::Animator;
    const aylo::core::asset::AssetId hand = aylo::plugins::animation::boneId("hand_r");
    capsules()->edit(crateId).editNode(0).values.set(components(), Animator{.speed = 2.0F});
    const std::uint32_t crate = *level().findNode("crate");

    panels::exposeBone(*editor, crate, "hand_r", true);
    const Animator* animator = node("crate").values.get<Animator>(components());
    ASSERT_NE(animator, nullptr);
    EXPECT_EQ(animator->exposedBones, std::vector{hand});
    EXPECT_EQ(animator->speed, 2.0F);  // what its capsule gives it stays
    EXPECT_TRUE(editor->isEditedUnsaved());

    panels::exposeBone(*editor, crate, "hand_r", false);
    EXPECT_TRUE(node("crate").values.get<Animator>(components())->exposedBones.empty());
    panels::exposeBone(*editor, 0, "hand_r", true);  // nothing is animated there
    EXPECT_EQ(level().getNodes()[0].values.get<Animator>(components()), nullptr);
}

TEST_F(EditorInstanceTest, AClickSelectsTheInstanceThenWhatIsInsideIt) {
    app->runFrame();  // the scene with its instances
    aylo::ecs::World& world = app->getWorld();
    const capsule::Capsules& all = *std::as_const(world).getResources().get<capsule::Capsules>();
    const std::uint32_t crate = *level().findNode("crate");
    const auto lid = scene::entityOfPicked(world, all, level(), {.node = crate, .path = {1}});
    ASSERT_TRUE(lid);
    EXPECT_EQ(scene::nodeOfEntity(world, level(), *lid), crate);
    const auto picked = scene::pickedNodeOf(world, all, level(), *lid);
    ASSERT_TRUE(picked);
    EXPECT_EQ(picked->node, crate);
    EXPECT_EQ(picked->path, std::vector<std::uint32_t>{1});

    panels::selectEntity(*editor, *lid);
    EXPECT_EQ(editor->selectedNode, crate);
    EXPECT_FALSE(editor->selectedInner);
    panels::selectEntity(*editor, *lid);
    ASSERT_TRUE(editor->getSelectedInner());
    EXPECT_EQ(editor->getSelectedInner()->path, std::vector<std::uint32_t>{1});
    EXPECT_EQ(editor->getSelectedInnerEntity(), *lid);

    // Something a script spawned under the lid has no node: it stands for the lid.
    const aylo::ecs::Entity spawned = world.spawn(Transform3D{});
    world.setParent(spawned, *lid);
    EXPECT_EQ(scene::pickedNodeOf(world, all, level(), spawned)->path, std::vector<std::uint32_t>{1});

    panels::selectEntity(*editor, std::nullopt);
    EXPECT_FALSE(editor->selectedNode);
    EXPECT_FALSE(editor->getSelectedInnerEntity());
}

TEST_F(EditorInstanceTest, FindsAPartOfAnInstanceOfAnInstance) {
    // actors/stack.actor: a crate with a flag on it.
    ASSERT_EQ(scene::createCapsuleFile(app->getWorld(), assets(), "actors/stack.actor"), std::nullopt);
    const auto stackId = capsule::CapsuleId::fromPath("actors/stack.actor");
    capsule::Capsule& stack = capsules()->edit(stackId);
    const auto upper = scene::placeInstance(stack, *capsules(), components(), 0, "actors/crate.actor", {});
    stack.addNode("Flag", upper);
    ASSERT_TRUE(panels::changeScene(*editor, "Place", [&](capsule::Capsule& copy) {
        return std::optional{
            std::vector{scene::placeInstance(copy, *capsules(), components(), 0, "actors/stack.actor", {})}};
    }));
    const capsule::Capsules& all = *std::as_const(app->getWorld()).getResources().get<capsule::Capsules>();
    app->runFrame();
    const std::uint32_t placed = *level().findNode("stack");
    const std::uint32_t flag = *all.find(stackId)->findNode("crate/Flag");
    for (const std::vector<std::uint32_t>& path : {std::vector{upper}, std::vector{upper, 1U}, std::vector{flag}}) {
        SCOPED_TRACE(path.back());
        const auto entity = scene::entityOfPicked(app->getWorld(), all, level(), {.node = placed, .path = path});
        ASSERT_TRUE(entity);
        EXPECT_EQ(scene::pickedNodeOf(app->getWorld(), all, level(), *entity)->path, path);
    }
    const capsule::CapsuleNode& instance = node("stack");
    EXPECT_TRUE(scene::isAbove(all, instance, std::array{upper}, std::array{upper, 1U}));  // the lid of the upper crate
    EXPECT_TRUE(scene::isAbove(all, instance, std::array{upper}, std::array{flag}));
    EXPECT_FALSE(scene::isAbove(all, instance, std::array{upper}, std::array{upper}));
    EXPECT_FALSE(scene::isAbove(all, instance, std::array{flag}, std::array{upper, 1U}));
}

TEST_F(EditorInstanceTest, AppliesAChangeToTheCapsuleAndItsFile) {
    const std::uint32_t second = *level().findNode("crate2");
    panels::applyToCapsule(*editor, second, {rigidBody()});
    EXPECT_EQ(crateMass(), 5.0F);
    EXPECT_FALSE(node("crate2").values.has(rigidBody()));  // it comes from the capsule now
    EXPECT_TRUE(node("crate2").values.get<Transform3D>(components()) != nullptr);
    std::ifstream file{assets() / "actors/crate.actor"};
    const std::string text{std::istreambuf_iterator<char>{file}, {}};
    EXPECT_NE(text.find("mass = 5"), std::string::npos) << text;
    EXPECT_EQ(std::ranges::find(editor->unsaved, crateId), editor->unsaved.end());
    EXPECT_TRUE(editor->isEditedUnsaved());
    EXPECT_TRUE(editor->history.canUndo(crateId));
}

TEST_F(EditorInstanceTest, ApplyingLeavesACapsuleWithOtherChangesToBeSaved) {
    editor->unsaved.push_back(crateId);
    panels::applyToCapsule(*editor, *level().findNode("crate2"), {rigidBody()});
    EXPECT_EQ(crateMass(), 5.0F);
    std::ifstream file{assets() / "actors/crate.actor"};
    const std::string text{std::istreambuf_iterator<char>{file}, {}};
    EXPECT_EQ(text.find("mass = 5"), std::string::npos) << text;
    EXPECT_NE(std::ranges::find(editor->unsaved, crateId), editor->unsaved.end());
}

TEST_F(EditorInstanceTest, RevertsToWhatTheCapsuleHas) {
    panels::revertToCapsule(*editor, *level().findNode("crate2"), {rigidBody()});
    EXPECT_FALSE(node("crate2").values.has(rigidBody()));
    EXPECT_EQ(crateMass(), 2.0F);
}

TEST_F(EditorInstanceTest, DoesNotApplyAValueThatNamesANodeOfTheScene) {
    ASSERT_TRUE(panels::changeScene(*editor, "Point", [&](capsule::Capsule& copy) {
        const std::uint32_t second = *copy.findNode("crate2");
        copy.editNode(second).values.set(
            components(), aylo::plugins::physics::Joint3D{.connected = capsule::makeNodeReference(copy.getId(), 1)});
        return std::optional{std::vector{second}};
    }));
    const auto joint = *components().find("aylo.Joint3D");
    const std::uint32_t second = *level().findNode("crate2");
    EXPECT_TRUE(scene::whyNotApplied(level(), node("crate2"), joint));
    EXPECT_FALSE(scene::whyNotApplied(level(), node("crate2"), rigidBody()));
    panels::applyToCapsule(*editor, second, {joint});
    EXPECT_TRUE(node("crate2").values.has(joint));
    EXPECT_FALSE(capsules()->find(crateId)->getNodes()[0].values.has(joint));
    EXPECT_TRUE(editor->status.starts_with("Not applied: ")) << editor->status;
}

TEST_F(EditorInstanceTest, FindsWhatSwitchesANodeOff) {
    const auto disabled = *components().find("aylo.Disabled");
    auto all = capsules();
    const capsule::Capsule& crate = *all->find(crateId);
    const scene::InnerNode instance{.capsule = &level(), .node = *level().findNode("crate")};
    EXPECT_FALSE(scene::findDisabled(*all, instance, disabled));
    all->edit(crateId).editNode(1).values.set(components(), aylo::ecs::Disabled{});  // the lid, not the crate
    EXPECT_FALSE(scene::findDisabled(*all, instance, disabled));
    EXPECT_EQ(scene::findDisabled(*all, {.capsule = &crate, .node = 1}, disabled)->node, 1U);
    all->edit(crateId).editNode(0).values.set(components(), aylo::ecs::Disabled{});
    const auto off = scene::findDisabled(*all, instance, disabled);
    ASSERT_TRUE(off);
    EXPECT_EQ(off->capsule->getId(), crateId);  // the root of its capsule, where it can be switched on
    EXPECT_EQ(off->node, 0U);
    EXPECT_FALSE(scene::findDisabled(*all, {.capsule = &crate, .node = 9}, disabled));
}

TEST_F(EditorInstanceTest, SwitchesANodeInsideAnInstanceOffInItsCapsule) {
    const auto disabled = *components().find("aylo.Disabled");
    const auto lid = [&]() -> const capsule::CapsuleNode& { return capsules()->find(crateId)->getNodes()[1]; };
    const auto file = [&] {
        std::ifstream read{assets() / "actors/crate.actor"};
        return std::string{std::istreambuf_iterator<char>{read}, {}};
    };
    const std::uint32_t before = level().getVersion();
    editor->activeChange = aylo::editor::ActiveChange{.capsule = crateId, .node = 1, .active = false};
    panels::setActiveInCapsule(*editor, crateId, 1, false);
    EXPECT_FALSE(editor->activeChange);
    EXPECT_TRUE(lid().values.has(disabled));
    EXPECT_NE(file().find("aylo.Disabled"), std::string::npos) << file();
    EXPECT_EQ(editor->status, "Applied to actors/crate.actor");
    EXPECT_TRUE(editor->history.canUndo(crateId));
    EXPECT_EQ(level().getVersion(), before);  // the scene itself did not change
    // Both instances of the scene get it.
    app->runFrame();
    const auto* pool = std::as_const(components()).findPool(disabled);
    ASSERT_NE(pool, nullptr);
    EXPECT_EQ(pool->getEntities().size(), 2U);
    panels::setActiveInCapsule(*editor, crateId, 1, true);
    EXPECT_FALSE(lid().values.has(disabled));
    EXPECT_EQ(file().find("aylo.Disabled"), std::string::npos) << file();
}

TEST_F(EditorInstanceTest, SwitchingANodeOffWaitsForTheSaveOfAChangedCapsule) {
    editor->unsaved.push_back(crateId);
    panels::setActiveInCapsule(*editor, crateId, 1, false);
    EXPECT_TRUE(capsules()->find(crateId)->getNodes()[1].values.has(*components().find("aylo.Disabled")));
    std::ifstream file{assets() / "actors/crate.actor"};
    const std::string text{std::istreambuf_iterator<char>{file}, {}};
    EXPECT_EQ(text.find("aylo.Disabled"), std::string::npos) << text;
    EXPECT_EQ(editor->status, "Applied to actors/crate.actor (not saved)");
    panels::setActiveInCapsule(*editor, crateId, 9, false);  // no such node: nothing happens
}

TEST_F(EditorInstanceTest, SelectingANodeLeavesTheOneInsideAnInstance) {
    const std::uint32_t first = *level().findNode("crate");
    editor->selectInner(first, std::array{1U});
    ASSERT_TRUE(editor->selectedInner);
    EXPECT_EQ(editor->selectedNode, first);
    editor->activeChange = aylo::editor::ActiveChange{.capsule = crateId, .node = 1, .active = false};
    editor->selectNodes(std::array{first});
    EXPECT_FALSE(editor->selectedInner);
    EXPECT_FALSE(editor->activeChange);  // not applied: dropped with the node it was for
}

TEST_F(EditorInstanceTest, ALockedInspectorKeepsItsNode) {
    const std::uint32_t first = *level().findNode("crate");
    const std::uint32_t second = *level().findNode("crate2");
    editor->selectNodes(std::array{first});
    editor->lockInspector();
    editor->selectNodes(std::array{second});
    EXPECT_EQ(editor->resolveInspectedNode(), first);
    editor->inspectAsset("actors/crate.actor", panels::AssetKind::kActor);
    EXPECT_TRUE(editor->inspectedAsset.empty());
    // Renamed, then with a node added before it: still the same node.
    editor->selectNodes(std::array{first});
    panels::renameNode(*editor, first, "Box");
    EXPECT_EQ(editor->resolveInspectedNode(), level().findNode("Box"));
    ASSERT_TRUE(panels::changeScene(*editor, "Delete", [&](capsule::Capsule& copy) {
        copy = scene::copyCapsule(copy, components(), {.removed = {*copy.findNode("crate2")}});
        return std::optional{std::vector{0U}};
    }));
    EXPECT_EQ(editor->resolveInspectedNode(), level().findNode("Box"));
    editor->unlockInspector();
    EXPECT_EQ(editor->resolveInspectedNode(), 0U);
}

TEST_F(EditorInstanceTest, TheInspectorUnlocksWhenItsNodeIsDeleted) {
    editor->selectNodes(std::array{*level().findNode("crate")});
    editor->lockInspector();
    ASSERT_TRUE(panels::changeScene(*editor, "Delete", [&](capsule::Capsule& copy) {
        copy = scene::copyCapsule(copy, components(), {.removed = {*copy.findNode("crate")}});
        return std::optional{std::vector{0U}};
    }));
    EXPECT_EQ(editor->resolveInspectedNode(), 0U);
    EXPECT_FALSE(editor->inspectorLock);
}

TEST_F(EditorInstanceTest, ALockedInspectorKeepsItsFile) {
    editor->inspectAsset("actors/crate.actor", panels::AssetKind::kActor);
    editor->lockInspector();
    editor->selectNodes(std::array{*level().findNode("crate")});
    editor->inspectNoAsset();
    EXPECT_EQ(editor->inspectedAsset, "actors/crate.actor");
    EXPECT_FALSE(editor->resolveInspectedNode());
    editor->unlockInspector();  // the node selected meanwhile
    EXPECT_TRUE(editor->inspectedAsset.empty());
}

TEST_F(EditorInstanceTest, AFieldGoesBackToAnotherValueAlone) {
    const aylo::ecs::ComponentInfo& info = *components().getRegistry().findById(rigidBody());
    RigidBody body{.mass = 7.0F, .linearDamping = 3.0F};
    const RigidBody base{.mass = 2.0F};
    const auto mass = std::ranges::find(info.type.fields, "mass", &aylo::ecs::FieldInfo::name);
    ASSERT_NE(mass, info.type.fields.end());
    panels::copyField(*mass, std::as_writable_bytes(std::span{&body, 1}), std::as_bytes(std::span{&base, 1}));
    EXPECT_EQ(body.mass, 2.0F);
    EXPECT_EQ(body.linearDamping, 3.0F);
}

TEST_F(EditorInstanceTest, AListFieldGoesBackToAnotherValueAlone) {
    const auto id = *components().find("aylo.MeshRenderer");
    const aylo::ecs::ComponentInfo& info = *components().getRegistry().findById(id);
    const auto list = std::ranges::find(info.type.fields, "materials", &aylo::ecs::FieldInfo::name);
    ASSERT_NE(list, info.type.fields.end());
    MeshRenderer shown;
    MeshRenderer base;
    base.materials.push_back(aylo::core::asset::AssetId::fromPath("a.material"));
    panels::copyField(*list, std::as_writable_bytes(std::span{&shown, 1}), std::as_bytes(std::span{&base, 1}));
    EXPECT_EQ(shown.materials, base.materials);
}

TEST_F(EditorObjectTest, AModelWearsTheMaterialHeldOverItUntilItLeaves) {
    std::filesystem::create_directories(assets() / "materials");
    std::ofstream{assets() / "materials/red.material"} << R"({"shader": "@aylo/lit.glsl"})";
    const aylo::core::asset::AssetId red = aylo::core::asset::AssetId::fromPath("materials/red.material");
    const aylo::ecs::Entity model = app->getWorld().spawn(MeshRenderer{});
    const auto material = [&] { return components().get<MeshRenderer>(model)->material; };
    EXPECT_TRUE(panels::tryMaterial(*editor, model, "materials/red.material"));
    EXPECT_EQ(material(), red);
    panels::settleMaterial(*editor);  // the end of a frame it was held over the model
    EXPECT_EQ(material(), red);
    panels::settleMaterial(*editor);  // the next one, where it was not
    EXPECT_EQ(material(), aylo::core::asset::AssetId{});
    // From one model to another.
    const aylo::ecs::Entity other = app->getWorld().spawn(MeshRenderer{});
    EXPECT_TRUE(panels::tryMaterial(*editor, model, "materials/red.material"));
    EXPECT_TRUE(panels::tryMaterial(*editor, other, "materials/red.material"));
    EXPECT_EQ(material(), aylo::core::asset::AssetId{});
    EXPECT_FALSE(panels::tryMaterial(*editor, app->getWorld().spawn(Transform3D{}), "materials/red.material"));
    EXPECT_FALSE(panels::tryMaterial(*editor, model, "materials/missing.material"));
}

TEST_F(EditorInstanceTest, AMaterialDroppedOnAnInstanceIsItsOwn) {
    capsules()->edit(crateId).editNode(0).values.set(components(), MeshRenderer{.castShadows = false});
    touch("materials/red.material");
    panels::placeAsset(*editor, "materials/red.material", {.parent = *level().findNode("crate")});
    const auto* own = node("crate").values.get<MeshRenderer>(components());
    ASSERT_NE(own, nullptr) << editor->status;
    EXPECT_EQ(own->material, aylo::core::asset::AssetId::fromPath("materials/red.material"));
    EXPECT_FALSE(own->castShadows);  // the rest as its capsule has it
}
