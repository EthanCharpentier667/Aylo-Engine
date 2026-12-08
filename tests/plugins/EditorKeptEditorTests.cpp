/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorKeptEditorTests
*/

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "aylo/ecs/resource/Resources.hpp"
#include "editor/scene/KeptEditor.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsulePlugin.hpp"
#include "plugins/capsule/Capsules.hpp"

namespace aylo::test::kept_editor {
struct Armor {
    std::int32_t value{0};
};
AYLO_ECS_COMPONENT(Armor, "test.keptEditor.Armor", value);
}  // namespace aylo::test::kept_editor

namespace {
namespace capsule = aylo::plugins::capsule;
namespace scene = aylo::editor::scene;
using aylo::test::kept_editor::Armor;

/// @brief An App with the capsule plugin, as the editor's App is built again on a reload: @p withArmor says whether
/// its game still declares Armor.
class KeptApp {
  public:
    KeptApp(const std::filesystem::path& assets, bool withArmor) {
        app.insertResource(aylo::plugins::AssetDirectory{.path = assets});
        if (withArmor) {
            static_cast<void>(app.getWorld().getComponents().registerType<Armor>());
        }
        app.addPlugin(capsule::CapsulePlugin{});
        app.finishPlugins();
    }

    capsule::Capsules& capsules() { return *app.getWorld().getResources().getMut<capsule::Capsules>(); }

    aylo::ecs::App app;
};

class KeptEditorTest : public ::testing::Test {
  protected:
    void SetUp() override { std::filesystem::create_directories(_assets); }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(_assets.parent_path(), error);
    }

    /// @return A tank: a root with Turret (and its Gun), Armor 7 on the gun, defined in @p into.
    static const capsule::Capsule& defineTank(KeptApp& into) {
        capsule::Capsule tank{"actors/tank.actor"};
        const std::uint32_t turret = tank.addNode("Turret", 0);
        const std::uint32_t gun = tank.addNode("Gun", turret);
        tank.editNode(gun).values.set(into.app.getWorld().getComponents(), Armor{.value = 7});
        return into.capsules().define(std::move(tank));
    }

    const std::filesystem::path _assets{std::filesystem::temp_directory_path() / "aylo-editor-kept" / "assets"};
};
}  // namespace

TEST_F(KeptEditorTest, KeepsTheSelectionByNodePathsAndTellsTheNodesGone) {
    KeptApp first{_assets, true};
    const capsule::Capsule& tank = defineTank(first);
    const std::vector<std::uint32_t> selected{2, 0, 9};  // 9 is no node: left out
    const scene::KeptSelection kept = scene::keepSelection(tank, selected);
    EXPECT_EQ(kept.capsule, "actors/tank.actor");
    EXPECT_EQ(kept.nodes, (std::vector<std::string>{"Turret/Gun", "."}));

    // The tank was changed on disk: Turret is now Head. The root is found again, the gun is not.
    capsule::Capsule changed{"actors/tank.actor"};
    static_cast<void>(changed.addNode("Gun", changed.addNode("Head", 0)));
    std::vector<std::string> missing;
    EXPECT_EQ(scene::findSelection(changed, kept, missing), (std::vector<std::uint32_t>{0}));
    EXPECT_EQ(missing, (std::vector<std::string>{"Turret/Gun"}));
}

TEST_F(KeptEditorTest, NothingSelectedKeepsNoCapsule) {
    KeptApp first{_assets, true};
    EXPECT_TRUE(scene::keepSelection(defineTank(first), {}).capsule.empty());
}

TEST_F(KeptEditorTest, AnUnsavedCapsuleOutlivesItsApp) {
    std::vector<scene::KeptCapsule> kept;
    {
        KeptApp first{_assets, true};
        const capsule::Capsule& tank = defineTank(first);
        kept.push_back(scene::keepCapsule(tank, first.app.getWorld().getComponents(), first.capsules()));
    }
    KeptApp second{_assets, true};
    const scene::RestoredCapsules restored =
        scene::restoreCapsules(kept, second.app.getWorld().getComponents(), second.capsules());
    EXPECT_TRUE(restored.errors.empty());
    EXPECT_EQ(restored.restored, (std::vector<std::string>{"actors/tank.actor"}));
    const capsule::Capsule* tank = second.capsules().find("actors/tank.actor");
    ASSERT_NE(tank, nullptr);
    ASSERT_EQ(tank->getNodes().size(), 3U);
    EXPECT_EQ(tank->getNodePath(2), "Turret/Gun");
    const Armor* armor = tank->getNodes()[2].values.get<Armor>(second.app.getWorld().getComponents());
    ASSERT_NE(armor, nullptr);
    EXPECT_EQ(armor->value, 7);
}

TEST_F(KeptEditorTest, AnUnsavedCapsuleThatNoLongerReadsIsDroppedWithItsReason) {
    std::vector<scene::KeptCapsule> kept;
    {
        KeptApp first{_assets, true};
        kept.push_back(scene::keepCapsule(defineTank(first), first.app.getWorld().getComponents(), first.capsules()));
    }
    KeptApp second{_assets, false};  // the game no longer declares Armor
    const scene::RestoredCapsules restored =
        scene::restoreCapsules(kept, second.app.getWorld().getComponents(), second.capsules());
    EXPECT_TRUE(restored.restored.empty());
    ASSERT_EQ(restored.errors.size(), 1U);
    EXPECT_NE(restored.errors.front().find("actors/tank.actor"), std::string::npos);
    EXPECT_EQ(second.capsules().find("actors/tank.actor"), nullptr);
}
