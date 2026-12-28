/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** NewGameTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/engine/CommandLine.hpp"
#include "aylo/engine/Exceptions.hpp"
#include "aylo/engine/project/NewGame.hpp"
#include "aylo/engine/scripting/SettingsLoader.hpp"

namespace project = aylo::engine::project;
using aylo::engine::exceptions::RuntimeError;

namespace {
/// @brief A folder of templates ("game", with a hidden folder, and "other"), removed when the test ends.
class NewGameTest : public ::testing::Test {
  protected:
    void SetUp() override {
        write("templates/game/project.luau", kProject);
        write("templates/game/scripts/main.luau", "print('hello')");
        write("templates/game/.vscode/settings.json", "{}");
        write("templates/other/project.luau", kProject);
        write("templates/notes/README.md", "not a game");
    }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(_root, error);
    }

    void write(const std::string& path, std::string_view text) const {
        std::filesystem::create_directories((_root / path).parent_path());
        std::ofstream{_root / path, std::ios::binary} << text;
    }

    [[nodiscard]] static std::string read(const std::filesystem::path& path) {
        std::ifstream file{path, std::ios::binary};
        return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
    }

    /// @return The message of the error a new game asked for by @p request ends with; empty if it was made.
    [[nodiscard]] static std::string errorOf(const project::NewGameRequest& request) {
        try {
            static_cast<void>(project::makeNewGame(request));
        } catch (const RuntimeError& error) {
            return error.what();
        }
        return {};
    }

    /// @return What asks for a game named @p title in @p output, in the test's folder.
    [[nodiscard]] project::NewGameRequest request(const std::string& title, const std::string& output) const {
        return {.title = title, .templateName = "game", .templates = _root / "templates", .output = _root / output};
    }

    /// @return The names of what the test's folder holds, sorted.
    [[nodiscard]] std::vector<std::string> list() const {
        std::vector<std::string> names;
        for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator{_root}) {
            names.push_back(entry.path().filename().string());
        }
        std::ranges::sort(names);
        return names;
    }

    static constexpr std::string_view kProject =
        "-- engine.settings.window.title = \"not this one\"\r\n"
        "if engine.isClient then\r\n"
        "\tengine.settings.window.title = 'It\\'s mine' -- the title\r\n"
        "end\r\n";

    const std::filesystem::path _root{std::filesystem::temp_directory_path() /
                                      std::format("aylo_new_game_{:08x}", std::random_device{}())};
};
}  // namespace

TEST_F(NewGameTest, CopiesTheTemplateAndNamesTheGame) {
    const std::filesystem::path made = project::makeNewGame(request("Space Miner", "games/space-miner"));
    EXPECT_EQ(made, _root / "games" / "space-miner");
    EXPECT_EQ(read(made / "scripts/main.luau"), "print('hello')");
    EXPECT_TRUE(std::filesystem::exists(made / ".vscode/settings.json"));
    EXPECT_EQ(read(made / "project.luau"),
              "-- engine.settings.window.title = \"not this one\"\r\n"
              "if engine.isClient then\r\n"
              "\tengine.settings.window.title = \"Space Miner\" -- the title\r\n"
              "end\r\n");
    EXPECT_EQ(read(_root / "templates/game/project.luau"), kProject);
}

TEST_F(NewGameTest, AnyNameGivesAProjectThatLoads) {
    int game = 0;
    for (const std::string title : {"Bob's \"best\" game", "C:\\new\\", "Épée 剣", "two\nlines\t1", "]] -- {}"}) {
        SCOPED_TRACE(title);
        const std::filesystem::path made = project::makeNewGame(request(title, std::format("game{}", ++game)));
        const auto settings = aylo::engine::scripting::loadProjectSettings(
            made / "project.luau", aylo::ecs::RunMode::kClient, aylo::engine::CommandLine{}, false);
        EXPECT_EQ(settings.getString("window.title", ""), title);
    }
}

TEST_F(NewGameTest, RefusesAFolderThatExistsAndLeavesItAlone) {
    write("mine/save.txt", "precious");
    EXPECT_NE(errorOf(request("Mine", "mine")).find("exists already"), std::string::npos);
    EXPECT_NE(errorOf(request("Mine", "mine/")).find("exists already"), std::string::npos);
    EXPECT_EQ(read(_root / "mine/save.txt"), "precious");
    EXPECT_EQ(list(), (std::vector<std::string>{"mine", "templates"}));
}

TEST_F(NewGameTest, NamesTheTemplatesThereAre) {
    EXPECT_EQ(project::listTemplates(_root / "templates"), (std::vector<std::string>{"game", "other"}));
    project::NewGameRequest unknown = request("Mine", "mine");
    for (const std::string name : {"notes", "../templates/game", ""}) {
        unknown.templateName = name;
        EXPECT_NE(errorOf(unknown).find("there are: game, other"), std::string::npos) << errorOf(unknown);
    }
    unknown.templates = _root / "nowhere";
    EXPECT_NE(errorOf(unknown).find("There is no template"), std::string::npos);
    EXPECT_NE(errorOf(request(" ", "mine")).find("empty"), std::string::npos);
    EXPECT_EQ(list(), (std::vector<std::string>{"templates"}));
}

TEST_F(NewGameTest, LeavesNothingWhenItFails) {
    write("templates/untitled/project.luau", "engine.settings.window = { title = 'a table' }\n");
    project::NewGameRequest untitled = request("Mine", "deep/er/mine");
    untitled.templateName = "untitled";
    EXPECT_NE(errorOf(untitled).find("window.title"), std::string::npos);
    write("file", "");
    EXPECT_FALSE(errorOf(request("Mine", "file/mine")).empty());  // no folder can be made in a file
    EXPECT_EQ(list(), (std::vector<std::string>{"file", "templates"}));
}

TEST_F(NewGameTest, EveryGameOfTheReleaseCanBeNamed) {
    for (const std::string game : {"template", "star_catcher", "atelier"}) {
        std::string text = read(std::filesystem::path{AYLO_TEST_GAMES} / game / "game" / "project.luau");
        ASSERT_FALSE(text.empty()) << game;
        EXPECT_NE(project::withWindowTitle(text, "Mine").find("window.title = \"Mine\""), std::string::npos) << game;
    }
}

TEST(NewGameFolder, IsTheNameWithoutWhatAFolderCannotHave) {
    EXPECT_EQ(project::folderNameOf("Space Miner"), "Space Miner");
    EXPECT_EQ(project::folderNameOf("Bob's \"best\" game?"), "Bob's best game");
    EXPECT_EQ(project::folderNameOf("../../etc."), "etc");
    EXPECT_EQ(project::folderNameOf("Épée"), "Épée");
    EXPECT_EQ(project::folderNameOf("???"), "");
}
