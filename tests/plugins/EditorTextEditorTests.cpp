/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorTextEditorTests
*/

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "editor/process/CommandLine.hpp"
#include "editor/process/Detached.hpp"
#include "editor/shell/TextEditor.hpp"

namespace {
namespace process = aylo::editor::process;
namespace shell = aylo::editor::shell;

using Words = std::vector<std::string>;
}  // namespace

TEST(EditorCommandLine, SplitsACommandIntoItsWords) {
    EXPECT_EQ(process::splitCommand("subl -n  --wait"), (Words{"subl", "-n", "--wait"}));
    EXPECT_EQ(process::splitCommand(R"(open -a "Visual Studio Code")"), (Words{"open", "-a", "Visual Studio Code"}));
    EXPECT_EQ(process::splitCommand(R"("C:\Program Files\x.exe" '')"), (Words{R"(C:\Program Files\x.exe)", ""}));
    EXPECT_TRUE(process::splitCommand("  ").empty());
}

TEST(EditorCommandLine, QuotesAnArgumentForWindows) {
    EXPECT_EQ(process::quoteForWindows("a.scene"), "a.scene");
    EXPECT_EQ(process::quoteForWindows("a b.scene"), R"("a b.scene")");
    EXPECT_EQ(process::quoteForWindows(R"(a "b\")"), R"("a \"b\\\"")");
    EXPECT_EQ(process::quoteForWindows(R"(C:\my games\)"), R"("C:\my games\\")");
    EXPECT_EQ(process::quoteForWindows(""), R"("")");
}

TEST(EditorTextEditor, NamesEachEditorOnceAndTheSystemsLast) {
    std::set<std::string_view> names;
    for (const shell::TextEditorInfo& editor : shell::getTextEditors()) {
        EXPECT_TRUE(names.insert(editor.name).second) << editor.name;
        EXPECT_FALSE(editor.label.empty());
    }
    EXPECT_EQ(shell::getTextEditors().back().name, "system");
}

TEST(EditorTextEditor, RefusesAProgramThatIsNotInstalled) {
    EXPECT_EQ(shell::findTextEditor("no-such-editor-for-the-tests", "a.actor"), std::nullopt);
    EXPECT_EQ(shell::findTextEditor("/no/such/editor -n", "a.actor"), std::nullopt);
    EXPECT_EQ(shell::findTextEditor("", "a.actor"), std::nullopt);
    EXPECT_FALSE(shell::openInTextEditor("no-such-editor-for-the-tests", "a.actor"));
}

#ifndef _WIN32
TEST(EditorTextEditor, GivesTheFileAfterTheArgumentsOfTheCommand) {
    const auto command = shell::findTextEditor("sh -c 'exit 0'", "/game/it's a b.actor");
    ASSERT_TRUE(command);
    EXPECT_EQ(command->program.filename(), "sh");
    EXPECT_EQ(command->args, (Words{"-c", "exit 0", "/game/it's a b.actor"}));
}

TEST(EditorTextEditor, StartsTheProgramWithoutWaitingForIt) {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "aylo it's $HOME opened.txt";
    std::filesystem::remove(file);
    const auto before = std::chrono::steady_clock::now();
    ASSERT_TRUE(process::launchDetached(
        {.program = "/bin/sh", .args = {"-c", "echo done > \"$1\"; sleep 3", "sh", file.string()}}));
    EXPECT_LT(std::chrono::steady_clock::now() - before, std::chrono::seconds{2});
    for (int tries = 0; tries < 200 && !std::filesystem::exists(file); ++tries) {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    EXPECT_TRUE(std::filesystem::exists(file));
    std::filesystem::remove(file);
}
#endif
