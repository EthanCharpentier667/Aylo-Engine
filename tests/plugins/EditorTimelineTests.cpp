/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorTimelineTests
*/

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>

#include "editor/scene/Timeline.hpp"

namespace {
namespace scene = aylo::editor::scene;

constexpr auto kCopy = [](int value) { return value; };

/// @brief A document that is a number, its timeline, and the editor's clock.
class TimelineTest : public ::testing::Test {
  protected:
    void SetUp() override {
        static_cast<void>(timeline.endStep(value, revision, kCopy));  // opened from its file
        timeline.markSaved();
    }

    /// @brief One edit, as the editor makes it: a change named @p label, then the end of the frame.
    void edit(int to, const std::string& label = {}) {
        value = to;
        timeline.changed(label, ++clock);
        static_cast<void>(timeline.endStep(value, revision, kCopy));
    }

    void undo() {
        const std::optional<int> restored = timeline.undo(value, kCopy, ++clock);
        ASSERT_TRUE(restored.has_value());
        value = *restored;
        static_cast<void>(timeline.endStep(value, revision, kCopy));
    }

    void redo() {
        const std::optional<int> restored = timeline.redo(value, kCopy, ++clock);
        ASSERT_TRUE(restored.has_value());
        value = *restored;
        static_cast<void>(timeline.endStep(value, revision, kCopy));
    }

    int value{1};
    std::uint64_t revision{0};
    std::uint64_t clock{0};
    scene::Timeline<int> timeline{100};
};
}  // namespace

TEST_F(TimelineTest, KnowsWhenUndoComesBackToTheSavedState) {
    EXPECT_TRUE(timeline.isAtSaved());
    edit(2);
    edit(3);
    EXPECT_FALSE(timeline.isAtSaved());
    undo();
    EXPECT_FALSE(timeline.isAtSaved());
    undo();
    EXPECT_EQ(value, 1);
    EXPECT_TRUE(timeline.isAtSaved());
    redo();
    EXPECT_FALSE(timeline.isAtSaved());
}

TEST_F(TimelineTest, KnowsTheSavedStateWhenItWasSavedAfterEdits) {
    edit(2);
    timeline.markSaved();  // File > Save
    edit(3);
    undo();
    EXPECT_EQ(value, 2);
    EXPECT_TRUE(timeline.isAtSaved());
    undo();
    EXPECT_FALSE(timeline.isAtSaved());
}

TEST_F(TimelineTest, IsNotAtTheSavedStateDuringAStep) {
    value = 2;
    timeline.changed("Edit", ++clock);
    EXPECT_FALSE(timeline.isAtSaved());
}

TEST_F(TimelineTest, NamesTheStepsItUndoesAndRedoes) {
    EXPECT_FALSE(timeline.nextUndo().has_value());
    edit(2, "Move 'ship'");
    edit(3, "Rename 'ship'");
    ASSERT_TRUE(timeline.nextUndo().has_value());
    EXPECT_EQ(timeline.nextUndo()->label, "Rename 'ship'");
    undo();
    EXPECT_EQ(timeline.nextUndo()->label, "Move 'ship'");
    ASSERT_TRUE(timeline.nextRedo().has_value());
    EXPECT_EQ(timeline.nextRedo()->label, "Rename 'ship'");
}

TEST_F(TimelineTest, KeepsTheLabelOfTheFirstChangeOfAStep) {
    value = 2;
    timeline.changed("Drag 'speed'", ++clock);
    value = 3;
    timeline.changed("Something else", ++clock);
    static_cast<void>(timeline.endStep(value, revision, kCopy));
    EXPECT_EQ(timeline.nextUndo()->label, "Drag 'speed'");
}

TEST_F(TimelineTest, StampsEachStepWhenItIsPushed) {
    edit(2);
    const std::uint64_t edited = timeline.nextUndo()->stamp;
    edit(3);
    EXPECT_GT(timeline.nextUndo()->stamp, edited);
    undo();
    EXPECT_EQ(timeline.nextRedo()->stamp, clock);  // the undo just made
}

TEST_F(TimelineTest, StartsOverWhenTheDocumentIsReadAgainFromItsFile) {
    edit(2);
    edit(3);
    value = 7;  // the file changed on disk and was read again: a new revision, with no changed()
    ++revision;
    EXPECT_TRUE(timeline.endStep(value, revision, kCopy));
    EXPECT_FALSE(timeline.nextUndo().has_value());
    EXPECT_FALSE(timeline.nextRedo().has_value());
    EXPECT_TRUE(timeline.isAtSaved());
    edit(8);
    undo();
    EXPECT_EQ(value, 7);
}

TEST_F(TimelineTest, AnEditOrAnUndoThatReplacesTheDocumentIsNotARead) {
    value = 2;
    timeline.changed("Edit", ++clock);
    ++revision;  // the edit replaced it where it lives (Capsules::define())
    EXPECT_FALSE(timeline.endStep(value, revision, kCopy));
    const std::optional<int> restored = timeline.undo(value, kCopy, ++clock);
    ASSERT_TRUE(restored.has_value());
    value = *restored;
    ++revision;  // putting it back replaces it too
    EXPECT_FALSE(timeline.endStep(value, revision, kCopy));
    EXPECT_TRUE(timeline.nextRedo().has_value());
}

TEST(KeyedHistory, KeepsOneTimelinePerDocumentAndForgetsOne) {
    scene::KeyedHistory<int, int> history;
    static_cast<void>(history.endStep(1, 10, 0, kCopy));
    static_cast<void>(history.endStep(2, 20, 0, kCopy));
    history.changed(1, "Edit one", 1);
    static_cast<void>(history.endStep(1, 11, 0, kCopy));
    EXPECT_TRUE(history.canUndo(1));
    EXPECT_FALSE(history.canUndo(2));
    EXPECT_EQ(history.undo(1, 11, kCopy, 2), std::optional<int>{10});
    history.changed(3, "Never seen", 3);  // not recorded: nothing to go back to
    EXPECT_FALSE(history.canUndo(3));
    history.forget(1);
    EXPECT_FALSE(history.canRedo(1));
    EXPECT_FALSE(history.isAtSaved(1));
}
