/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorSceneEditTests
*/

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <iterator>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/command/Commands.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/entity/Entity.hpp"
#include "aylo/ecs/entity/Name.hpp"
#include "aylo/ecs/hierarchy/Children.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsulePlugin.hpp"
#include "plugins/capsule/CapsuleSpawn.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/capsule/LoadedCapsule.hpp"
#include "plugins/capsule/NodeReference.hpp"
#include "plugins/capsule/exceptions/CapsuleException.hpp"
#include "plugins/transform/Transform.hpp"

namespace aylo::test::scene_edit {
struct Health {
    std::int32_t value{0};
};
AYLO_ECS_COMPONENT(Health, "test.sceneEdit.Health", value);

struct Aim {
    aylo::ecs::Entity target;
};
AYLO_ECS_COMPONENT(Aim, "test.sceneEdit.Aim", target);
}  // namespace aylo::test::scene_edit

namespace {
namespace capsule = aylo::plugins::capsule;
namespace scene = aylo::editor::scene;
using aylo::test::scene_edit::Aim;
using aylo::test::scene_edit::Health;

/// @brief An App with the capsule plugin over a game folder of its own, and a boss: a root with Left (and its Gun)
/// and Right.
class SceneEditTest : public ::testing::Test {
  protected:
    void SetUp() override {
        std::filesystem::create_directories(_assets);
        app.insertResource(aylo::plugins::AssetDirectory{.path = _assets});
        static_cast<void>(app.getWorld().getComponents().registerType<Health>());
        app.addPlugin(capsule::CapsulePlugin{});
        app.finishPlugins();
        capsule::Capsule boss{"actors/boss.actor"};
        set(boss, 0, 100);
        const std::uint32_t left = boss.addNode("Left", 0);
        set(boss, left, 1);
        set(boss, boss.addNode("Gun", left), 2);
        set(boss, boss.addNode("Right", 0), 3);
        capsules().define(std::move(boss));
    }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(_assets.parent_path(), error);
    }

    /// @brief Gives node @p node of @p capsule a Health of @p value.
    void set(capsule::Capsule& capsule, std::uint32_t node, std::int32_t value) {
        capsule.editNode(node).values.set(app.getWorld().getComponents(), Health{.value = value});
    }

    capsule::Capsules& capsules() { return *app.getWorld().getResources().getMut<capsule::Capsules>(); }
    const capsule::Capsule& boss() { return *capsules().find("actors/boss.actor"); }

    /// @return The paths of the nodes of @p capsule, in order.
    static std::vector<std::string> pathsOf(const capsule::Capsule& capsule) {
        std::vector<std::string> paths;
        for (std::size_t node = 0; node < capsule.getNodes().size(); ++node) {
            paths.push_back(capsule.getNodePath(node));
        }
        return paths;
    }

    /// @return The Health of node @p node of @p capsule.
    std::int32_t healthOf(const capsule::Capsule& capsule, std::size_t node) {
        return capsule.getNodes()[node].values.get<Health>(app.getWorld().getComponents())->value;
    }

    const std::filesystem::path _assets{std::filesystem::temp_directory_path() / "aylo-editor-scene-edit" / "assets"};
    aylo::ecs::App app;  ///< The App holding the capsules.
};
}  // namespace

TEST(EditorSceneEdit, ValidatesNodeNames) {
    EXPECT_TRUE(scene::isValidNodeName("Turret"));
    EXPECT_FALSE(scene::isValidNodeName(""));
    EXPECT_FALSE(scene::isValidNodeName("."));
    EXPECT_FALSE(scene::isValidNodeName(".."));
    EXPECT_FALSE(scene::isValidNodeName("a/b"));
}

TEST_F(SceneEditTest, ListsTheChildrenOfANode) {
    EXPECT_EQ(scene::childrenOf(boss(), 0), (std::vector<std::uint32_t>{1, 3}));
    EXPECT_EQ(scene::childrenOf(boss(), 1), (std::vector<std::uint32_t>{2}));
    EXPECT_TRUE(scene::childrenOf(boss(), 2).empty());
}

TEST_F(SceneEditTest, KnowsTheSubtreeOfANode) {
    EXPECT_TRUE(scene::isInSubtree(boss(), 2, 1));
    EXPECT_TRUE(scene::isInSubtree(boss(), 1, 1));
    EXPECT_TRUE(scene::isInSubtree(boss(), 3, 0));
    EXPECT_FALSE(scene::isInSubtree(boss(), 3, 1));
}

TEST_F(SceneEditTest, FindsAFreeNameAmongTheSiblings) {
    EXPECT_EQ(scene::uniqueChildName(boss(), 0, "Top"), "Top");
    EXPECT_EQ(scene::uniqueChildName(boss(), 0, "Left"), "Left2");
    EXPECT_EQ(scene::uniqueChildName(boss(), 1, "Left"), "Left");  // only siblings count
    EXPECT_EQ(scene::uniqueChildName(boss(), 0, "a/b"), "Node");
}

TEST_F(SceneEditTest, CopiesACapsuleWithItsValues) {
    const capsule::Capsule copy = scene::copyCapsule(boss(), app.getWorld().getComponents());
    EXPECT_EQ(copy.getPath(), "actors/boss.actor");
    EXPECT_EQ(pathsOf(copy), pathsOf(boss()));
    for (std::size_t node = 0; node < copy.getNodes().size(); ++node) {
        EXPECT_EQ(healthOf(copy, node), healthOf(boss(), node));
    }
}

TEST_F(SceneEditTest, RemovesANodeWithItsSubtree) {
    const capsule::Capsule copy = scene::copyCapsule(boss(), app.getWorld().getComponents(), {.removed = {1}});
    EXPECT_EQ(pathsOf(copy), (std::vector<std::string>{".", "Right"}));
    EXPECT_EQ(healthOf(copy, 1), 3);
}

TEST_F(SceneEditTest, MovesANodeLastUnderItsNewParent) {
    const capsule::Capsule copy =
        scene::copyCapsule(boss(), app.getWorld().getComponents(), {.moved = std::pair{3U, 1U}});
    EXPECT_EQ(pathsOf(copy), (std::vector<std::string>{".", "Left", "Left/Gun", "Left/Right"}));
    EXPECT_EQ(healthOf(copy, 3), 3);
}

TEST_F(SceneEditTest, RenamesAMovedNodeWhoseNameItsNewSiblingsHave) {
    capsule::Capsule twins = scene::copyCapsule(boss(), app.getWorld().getComponents());
    static_cast<void>(scene::addChild(twins, 0, "Gun"));
    const capsule::Capsule copy =
        scene::copyCapsule(twins, app.getWorld().getComponents(), {.moved = std::pair{4U, 1U}});
    EXPECT_EQ(pathsOf(copy), (std::vector<std::string>{".", "Left", "Left/Gun", "Left/Gun2", "Right"}));
}

TEST_F(SceneEditTest, AnEntityFieldFollowsItsNodeWhenTheTreeChanges) {
    // The root aims at Left (node 1) and Right at Left's Gun (node 2): moving Left under Right renumbers both, and
    // removing Left leaves Right's aim naming no node, shown missing.
    auto& components = app.getWorld().getComponents();
    const capsule::CapsuleId id = boss().getId();
    capsule::Capsule aimed = scene::copyCapsule(boss(), components);
    aimed.editNode(0).values.set(components, Aim{.target = capsule::makeNodeReference(id, 1)});
    aimed.editNode(3).values.set(components, Aim{.target = capsule::makeNodeReference(id, 2)});

    const capsule::Capsule moved = scene::copyCapsule(aimed, components, {.moved = std::pair{1U, 3U}});
    ASSERT_EQ(pathsOf(moved), (std::vector<std::string>{".", "Right", "Right/Left", "Right/Left/Gun"}));
    EXPECT_EQ(capsule::referencedNode(moved.getNodes()[0].values.get<Aim>(components)->target, id), 2U);
    EXPECT_EQ(capsule::referencedNode(moved.getNodes()[1].values.get<Aim>(components)->target, id), 3U);

    const capsule::Capsule removed = scene::copyCapsule(aimed, components, {.removed = {1}});
    ASSERT_EQ(pathsOf(removed), (std::vector<std::string>{".", "Right"}));
    const aylo::ecs::Entity missing = removed.getNodes()[1].values.get<Aim>(components)->target;
    EXPECT_FALSE(missing.isNull());
    EXPECT_GE(capsule::referencedNode(missing, id).value_or(0), removed.getNodes().size());
}

TEST_F(SceneEditTest, RemovesSeveralNodesAtOnce) {
    const capsule::Capsule copy = scene::copyCapsule(boss(), app.getWorld().getComponents(), {.removed = {2, 3}});
    EXPECT_EQ(pathsOf(copy), (std::vector<std::string>{".", "Left"}));
}

TEST_F(SceneEditTest, KeepsOnlyTheTopmostOfTheSelectedNodes) {
    const std::vector<std::uint32_t> selected{2, 0, 3, 1, 3};
    EXPECT_EQ(scene::topmostNodes(boss(), selected), (std::vector<std::uint32_t>{3, 1}));
}

TEST_F(SceneEditTest, DuplicatesNodesWithTheirSubtreesUnderTheSameParent) {
    auto& components = app.getWorld().getComponents();
    capsule::Capsule copy = scene::copyCapsule(boss(), components);
    const std::vector<std::uint32_t> selected{1, 2, 3};  // Gun is in Left's subtree: copied once, with Left
    const std::vector<std::uint32_t> copies = scene::duplicateNodes(copy, components, selected);
    EXPECT_EQ(pathsOf(copy),
              (std::vector<std::string>{".", "Left", "Left/Gun", "Right", "Left2", "Left2/Gun", "Right2"}));
    EXPECT_EQ(copies, (std::vector<std::uint32_t>{4, 6}));
    EXPECT_EQ(healthOf(copy, 4), 1);
    EXPECT_EQ(healthOf(copy, 5), 2);
    EXPECT_EQ(healthOf(copy, 6), 3);
}

TEST_F(SceneEditTest, ADuplicatedEntityFieldNamesTheCopyOfANodeCopiedWithIt) {
    // Left aims at its Gun, Right at Left and the root at Right: copying Left and Right, their copies aim at the
    // copies, and the root, not copied, still at Right.
    auto& components = app.getWorld().getComponents();
    const capsule::CapsuleId id = boss().getId();
    capsule::Capsule aimed = scene::copyCapsule(boss(), components);
    aimed.editNode(1).values.set(components, Aim{.target = capsule::makeNodeReference(id, 2)});
    aimed.editNode(3).values.set(components, Aim{.target = capsule::makeNodeReference(id, 1)});
    aimed.editNode(0).values.set(components, Aim{.target = capsule::makeNodeReference(id, 3)});
    const std::vector<std::uint32_t> selected{1, 3};
    static_cast<void>(scene::duplicateNodes(aimed, components, selected));
    ASSERT_EQ(pathsOf(aimed),
              (std::vector<std::string>{".", "Left", "Left/Gun", "Right", "Left2", "Left2/Gun", "Right2"}));
    EXPECT_EQ(capsule::referencedNode(aimed.getNodes()[4].values.get<Aim>(components)->target, id), 5U);
    EXPECT_EQ(capsule::referencedNode(aimed.getNodes()[6].values.get<Aim>(components)->target, id), 4U);
    EXPECT_EQ(capsule::referencedNode(aimed.getNodes()[1].values.get<Aim>(components)->target, id), 2U);
    EXPECT_EQ(capsule::referencedNode(aimed.getNodes()[0].values.get<Aim>(components)->target, id), 3U);
}

TEST_F(SceneEditTest, RefusesToRemoveOrMoveTheRootOrToMoveANodeUnderItself) {
    const auto& components = app.getWorld().getComponents();
    EXPECT_THROW(static_cast<void>(scene::copyCapsule(boss(), components, {.removed = {0}})),
                 capsule::exceptions::CapsuleException);
    EXPECT_THROW(static_cast<void>(scene::copyCapsule(boss(), components, {.moved = std::pair{0U, 1U}})),
                 capsule::exceptions::CapsuleException);
    EXPECT_THROW(static_cast<void>(scene::copyCapsule(boss(), components, {.moved = std::pair{1U, 2U}})),
                 capsule::exceptions::CapsuleException);
}

TEST_F(SceneEditTest, AddsAChildWithAFreeNameAndAnInstance) {
    capsule::Capsule copy = scene::copyCapsule(boss(), app.getWorld().getComponents());
    const std::uint32_t added = scene::addChild(
        copy, 0, "Right",
        capsule::CapsuleRef{.id = capsule::CapsuleId::fromPath("actors/turret.actor"), .path = "actors/turret.actor"});
    EXPECT_EQ(copy.getNodePath(added), "Right2");
    ASSERT_TRUE(copy.getNodes()[added].instance.has_value());
    EXPECT_EQ(copy.getNodes()[added].instance->path, "actors/turret.actor");
}

TEST_F(SceneEditTest, RenamesANodeUnlessASiblingHasTheName) {
    capsule::Capsule copy = scene::copyCapsule(boss(), app.getWorld().getComponents());
    EXPECT_TRUE(scene::renameNode(copy, 3, "Back"));
    EXPECT_EQ(copy.getNodePath(3), "Back");
    EXPECT_FALSE(scene::renameNode(copy, 3, "Left"));
    EXPECT_FALSE(scene::renameNode(copy, 3, "a/b"));
    EXPECT_FALSE(scene::renameNode(copy, 0, "Root"));
    EXPECT_EQ(copy.getNodePath(3), "Back");
}

TEST_F(SceneEditTest, ShowsACapsuleAsTheLevelAndRespawnsItWhenCommitted) {
    ASSERT_EQ(scene::open(app.getWorld(), boss().getId()), std::nullopt);
    const aylo::ecs::Entity root = app.getWorld().getResources().get<capsule::LoadedCapsule>()->root;
    ASSERT_TRUE(app.getWorld().isAlive(root));
    EXPECT_EQ(app.getWorld().getComponents().get<aylo::ecs::Name>(root)->value.view(), "boss");

    capsule::Capsule changed = scene::copyCapsule(boss(), app.getWorld().getComponents(), {.removed = {3}});
    set(changed, 0, 7);
    scene::commit(app.getWorld(), std::move(changed));
    app.runFrame();
    ASSERT_TRUE(app.getWorld().isAlive(root));
    EXPECT_EQ(app.getWorld().getComponents().get<Health>(root)->value, 7);
    EXPECT_EQ(app.getWorld().getComponents().get<aylo::ecs::Children>(root)->entities.size(), 1U);  // Left only
}

TEST_F(SceneEditTest, TellsWhyACapsuleCannotBeShown) {
    EXPECT_NE(scene::open(app.getWorld(), capsule::CapsuleId::fromPath("actors/missing.actor")), std::nullopt);
}

TEST_F(SceneEditTest, SavesACapsuleToItsFile) {
    std::filesystem::create_directories(_assets / "actors");
    ASSERT_EQ(scene::save(app.getWorld(), boss().getId(), _assets), std::nullopt);
    std::ifstream stream{_assets / "actors" / "boss.actor"};
    const std::string text{std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
    EXPECT_TRUE(text.contains("[node path=\"Left/Gun\"]"));
    EXPECT_TRUE(text.contains("test.sceneEdit.Health = { value = 100 }"));
}

TEST_F(SceneEditTest, CreatesAnEmptyCapsuleFileAndReadsIt) {
    ASSERT_EQ(scene::createCapsuleFile(app.getWorld(), _assets, "scenes/level.scene"), std::nullopt);
    EXPECT_TRUE(std::filesystem::exists(_assets / "scenes" / "level.scene"));
    const capsule::Capsule* level = capsules().find("scenes/level.scene");
    ASSERT_NE(level, nullptr);
    EXPECT_EQ(level->getNodes().size(), 1U);
}

TEST_F(SceneEditTest, RefusesToCreateAFileThatIsNotACapsuleOrThatExists) {
    EXPECT_NE(scene::createCapsuleFile(app.getWorld(), _assets, "notes.txt"), std::nullopt);
    ASSERT_EQ(scene::createCapsuleFile(app.getWorld(), _assets, "a.scene"), std::nullopt);
    EXPECT_NE(scene::createCapsuleFile(app.getWorld(), _assets, "a.scene"), std::nullopt);
}

TEST_F(SceneEditTest, PlacesACapsuleAtAPointKeepingTheRestOfItsTransform) {
    namespace transform = aylo::plugins::transform;
    auto& components = app.getWorld().getComponents();
    capsule::Capsule ship{"actors/ship.actor"};
    ship.editNode(0).values.set(
        components, transform::Transform2D{.position = {5.0F, 5.0F}, .rotation = 1.0F, .scale = {2.0F, 2.0F}});
    capsules().define(std::move(ship));
    capsules().define(capsule::Capsule{"actors/marker.actor"});  // no transform at all
    capsule::Capsule arena{"scenes/arena.scene"};

    const std::uint32_t first =
        scene::placeInstance(arena, capsules(), components, 0, "actors/ship.actor", {.at2D = glm::vec2{30.0F, 40.0F}});
    const std::uint32_t second = scene::placeInstance(arena, capsules(), components, 0, "actors/ship.actor",
                                                      {.at3D = glm::vec3{1.0F, 0.0F, 2.0F}});
    const std::uint32_t marker = scene::placeInstance(arena, capsules(), components, 0, "actors/marker.actor",
                                                      {.at3D = glm::vec3{1.0F, 0.0F, 2.0F}});

    const capsule::CapsuleNode& placed = arena.getNodes()[first];
    EXPECT_EQ(placed.name, "ship");
    ASSERT_TRUE(placed.instance);
    EXPECT_EQ(placed.instance->path, "actors/ship.actor");
    const auto* moved = placed.values.get<transform::Transform2D>(components);
    ASSERT_NE(moved, nullptr);
    EXPECT_EQ(moved->position, glm::vec2(30.0F, 40.0F));
    EXPECT_EQ(moved->rotation, 1.0F) << "only the position changes";
    EXPECT_EQ(moved->scale, glm::vec2(2.0F, 2.0F));

    EXPECT_EQ(arena.getNodes()[second].name, "ship2");
    EXPECT_EQ(arena.getNodes()[second].values.getCount(), 0U) << "a 3D point does not move a 2D capsule";
    const auto* grounded = arena.getNodes()[marker].values.get<transform::Transform3D>(components);
    ASSERT_NE(grounded, nullptr) << "a capsule with no transform takes the one of the view";
    EXPECT_EQ(grounded->position, glm::vec3(1.0F, 0.0F, 2.0F));
}
