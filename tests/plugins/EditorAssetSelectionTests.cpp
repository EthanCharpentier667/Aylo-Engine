/*
** EPITECH PROJECT, 2027
** aylo
** File description:
** EditorAssetSelectionTests
*/

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "editor/panels/AssetSelection.hpp"

namespace {
using aylo::editor::panels::AssetSelection;
using Click = AssetSelection::Click;
using Paths = std::vector<std::string>;

const Paths kShown{"a", "b", "c", "d"};
}  // namespace

TEST(AssetSelection, CtrlAddsAndRemovesAndShiftTakesWhatIsBetween) {
    AssetSelection selection;
    EXPECT_TRUE(selection.press(kShown, "b", Click::kAlone));
    EXPECT_TRUE(selection.press(kShown, "d", Click::kToggle));
    EXPECT_EQ(selection.getPaths(), (Paths{"b", "d"}));
    selection.press(kShown, "b", Click::kToggle);
    EXPECT_EQ(selection.getPaths(), Paths{"d"});

    selection.press(kShown, "c", Click::kAlone);
    selection.press(kShown, "a", Click::kExtend);
    EXPECT_EQ(selection.getPaths(), (Paths{"a", "b", "c"}));
    selection.press(kShown, "d", Click::kExtend);  // from c again
    EXPECT_EQ(selection.getPaths(), (Paths{"c", "d"}));

    selection.clear();
    selection.press(kShown, "b", Click::kExtend);  // from nowhere: alone
    EXPECT_EQ(selection.getPaths(), Paths{"b"});
    selection.selectAll(kShown);
    EXPECT_EQ(selection.getPaths(), kShown);
}

TEST(AssetSelection, APressOnOneOfSeveralKeepsThemForADrag) {
    AssetSelection selection;
    selection.selectAll(kShown);
    EXPECT_FALSE(selection.press(kShown, "b", Click::kAlone));
    EXPECT_EQ(selection.getPaths(), kShown);
    selection.selectOnly("b");  // let go where it was
    EXPECT_EQ(selection.getPaths(), Paths{"b"});
}

TEST(AssetSelection, FollowsARenameAndForgetsWhatIsGone) {
    AssetSelection selection;
    selection.selectAll(kShown);
    selection.rename([](const std::string& path) { return path == "a" ? "z" : path; });
    EXPECT_TRUE(selection.contains("z"));
    selection.keepOnly(Paths{"c", "z"});
    EXPECT_EQ(selection.getPaths(), (Paths{"z", "c"}));
}
