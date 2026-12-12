/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorHistoryTests
*/

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <utility>

#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/component/ComponentTraits.hpp"
#include "editor/scene/History.hpp"
#include "editor/scene/SceneEdit.hpp"
#include "editor/scene/Timeline.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/Capsules.hpp"

namespace aylo::test::history {
struct Health {
    std::int32_t value{0};
};
AYLO_ECS_COMPONENT(Health, "test.history.Health", value);
}  // namespace aylo::test::history

namespace {
namespace capsule = aylo::plugins::capsule;
namespace scene = aylo::editor::scene;
using aylo::test::history::Health;

/// @brief A capsule with a root whose Health the tests change, as the Inspector would, and its history.
class HistoryTest : public ::testing::Test {
  protected:
    void SetUp() override {
        static_cast<void>(components().registerType<Health>());
        setHealth(100);
        history.endStep(level, components());  // the editor opens the level: the history starts from it
    }

    aylo::ecs::Components& components() { return app.getWorld().getComponents(); }

    void setHealth(std::int32_t value) { level.editNode(0).values.set(components(), Health{.value = value}); }

    std::int32_t health() { return level.getNodes()[0].values.get<Health>(components())->value; }

    /// @brief One edit, as the editor makes it: a change, then the end of the frame with nothing held.
    void edit(std::int32_t value) {
        setHealth(value);
        history.changed(level.getId());
        history.endStep(level, components());
    }

    /// @brief Puts back what the history gave, as commit() does.
    void restore(std::optional<capsule::Capsule> restored) {
        ASSERT_TRUE(restored.has_value());
        level = std::move(*restored);
    }

    aylo::ecs::App app;
    capsule::Capsule level{"levels/one.scene"};
    scene::History history;
};
}  // namespace

TEST_F(HistoryTest, HasNothingToUndoBeforeAnEdit) {
    EXPECT_FALSE(history.canUndo(level.getId()));
    EXPECT_FALSE(history.canRedo(level.getId()));
    EXPECT_FALSE(history.undo(level, components()).has_value());
    EXPECT_FALSE(history.redo(level, components()).has_value());
}

TEST_F(HistoryTest, UndoesAndRedoesAnEdit) {
    edit(40);
    ASSERT_TRUE(history.canUndo(level.getId()));
    restore(history.undo(level, components()));
    EXPECT_EQ(health(), 100);
    EXPECT_FALSE(history.canUndo(level.getId()));
    ASSERT_TRUE(history.canRedo(level.getId()));
    restore(history.redo(level, components()));
    EXPECT_EQ(health(), 40);
    EXPECT_FALSE(history.canRedo(level.getId()));
}

TEST_F(HistoryTest, UndoesEditsInTheReverseOrder) {
    edit(40);
    edit(10);
    restore(history.undo(level, components()));
    EXPECT_EQ(health(), 40);
    restore(history.undo(level, components()));
    EXPECT_EQ(health(), 100);
}

TEST_F(HistoryTest, MakesOneStepOfChangesOverManyFrames) {
    for (std::int32_t value = 99; value >= 50; --value) {  // a slider dragged: a change a frame, the step held open
        setHealth(value);
        history.changed(level.getId());
        EXPECT_TRUE(history.isInStep(level.getId()));
    }
    history.endStep(level, components());  // released
    EXPECT_FALSE(history.isInStep(level.getId()));
    restore(history.undo(level, components()));
    EXPECT_EQ(health(), 100);
    EXPECT_FALSE(history.canUndo(level.getId()));
}

TEST_F(HistoryTest, ForgetsTheRedoOnANewEdit) {
    edit(40);
    restore(history.undo(level, components()));
    edit(70);
    EXPECT_FALSE(history.canRedo(level.getId()));
    restore(history.undo(level, components()));
    EXPECT_EQ(health(), 100);
}

TEST_F(HistoryTest, UndoesAStepStillGoingOn) {
    setHealth(5);
    history.changed(level.getId());
    restore(history.undo(level, components()));
    EXPECT_EQ(health(), 100);
    restore(history.redo(level, components()));
    EXPECT_EQ(health(), 5);
}

TEST_F(HistoryTest, KeepsOnlyTheNewestSteps) {
    scene::History limited{2};
    limited.endStep(level, components());
    for (const std::int32_t value : {1, 2, 3}) {
        setHealth(value);
        limited.changed(level.getId());
        limited.endStep(level, components());
    }
    restore(limited.undo(level, components()));
    restore(limited.undo(level, components()));
    EXPECT_EQ(health(), 1);  // the step from 100 to 1 is gone
    EXPECT_FALSE(limited.canUndo(level.getId()));
}

TEST_F(HistoryTest, IgnoresACapsuleItNeverSaw) {
    capsule::Capsule other{"levels/two.scene"};
    history.changed(other.getId());
    EXPECT_FALSE(history.canUndo(other.getId()));
}

TEST_F(HistoryTest, ForgetsACapsule) {
    edit(40);
    history.forget(level.getId());
    EXPECT_FALSE(history.canUndo(level.getId()));
}

TEST_F(HistoryTest, KeepsAHistoryPerCapsule) {
    capsule::Capsule other{"actors/ship.actor"};
    history.endStep(other, components());
    edit(40);
    EXPECT_TRUE(history.canUndo(level.getId()));
    EXPECT_FALSE(history.canUndo(other.getId()));
}

TEST_F(HistoryTest, NamesTheStepAnEditMade) {
    setHealth(40);
    history.changed(level.getId(), "Edit 'one'", 1);
    history.endStep(level, components());
    const std::optional<scene::StepInfo> step = history.nextUndo(level.getId());
    ASSERT_TRUE(step.has_value());
    EXPECT_EQ(step->label, "Edit 'one'");
    EXPECT_EQ(step->stamp, 1U);
}

TEST_F(HistoryTest, GoesBackToTheSavedCapsule) {
    history.markSaved(level.getId());  // opened from its file
    edit(40);
    EXPECT_FALSE(history.isAtSaved(level.getId()));
    restore(history.undo(level, components()));
    history.endStep(level, components());
    EXPECT_TRUE(history.isAtSaved(level.getId()));
}

TEST_F(HistoryTest, StartsOverWhenTheCapsuleIsReadAgainFromItsFile) {
    edit(40);
    capsule::Capsules capsules;
    capsules.define(scene::copyCapsule(level, components()));
    // Hot reload read the file again: Capsules::define() gives it a new version, with no edit of the editor.
    const capsule::Capsule& reread = capsules.define(scene::copyCapsule(level, components()));
    ASSERT_NE(reread.getVersion(), level.getVersion());
    EXPECT_TRUE(history.endStep(reread, components()));
    EXPECT_FALSE(history.canUndo(level.getId()));
    EXPECT_TRUE(history.isAtSaved(level.getId()));
}
