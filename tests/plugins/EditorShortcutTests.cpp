/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorShortcutTests
*/

#include <gtest/gtest.h>

#include "editor/gui/Shortcut.hpp"

namespace {
using aylo::editor::gui::shortcutText;

TEST(EditorShortcut, NamesCmdOnMacOS) {
    EXPECT_EQ(shortcutText("Z", true), "Cmd+Z");
    EXPECT_EQ(shortcutText("Shift+Z", true), "Cmd+Shift+Z");
}

TEST(EditorShortcut, NamesCtrlElsewhere) {
    EXPECT_EQ(shortcutText("Z", false), "Ctrl+Z");
    EXPECT_EQ(shortcutText("Shift+Z", false), "Ctrl+Shift+Z");
}
}  // namespace
