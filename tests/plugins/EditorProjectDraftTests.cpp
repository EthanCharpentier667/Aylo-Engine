/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorProjectDraftTests
*/

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "editor/project/ProjectDraft.hpp"
#include "editor/project/ProjectText.hpp"
#include "editor/project/SettingsCatalog.hpp"

namespace {
namespace project = aylo::editor::project;

/// @brief A `project.luau` in a folder of its own.
class EditorProjectDraft : public testing::Test {
  protected:
    EditorProjectDraft() {
        std::filesystem::create_directories(_folder);
        write("engine.settings.plugins = { \"aylo.Mesh\", \"aylo.Text\" }\n");
    }
    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(_folder, error);
    }

    /// @brief Writes @p text in the file, later than the last time.
    void write(std::string_view text) {
        {
            std::ofstream stream{file, std::ios::binary | std::ios::trunc};
            stream << text;
        }
        _written += std::chrono::seconds{2};
        std::filesystem::last_write_time(file, _written);
    }
    [[nodiscard]] std::string read() const {
        std::ifstream stream{file, std::ios::binary};
        return {std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
    }

  private:
    std::filesystem::path _folder{
        std::filesystem::temp_directory_path() /
        (std::string{"aylo-project-draft-"} + ::testing::UnitTest::GetInstance()->current_test_info()->name())};
    std::filesystem::file_time_type _written{std::filesystem::file_time_type::clock::now()};

  protected:
    std::filesystem::path file{_folder / "project.luau"};
    project::ProjectDraft draft;
};
}  // namespace

TEST_F(EditorProjectDraft, WritesItsChangesAtOnce) {
    const std::string before = read();
    draft.follow(file);
    EXPECT_FALSE(draft.isChanged());
    draft.text().removePlugin("aylo.Text");
    ASSERT_TRUE(draft.text().set("window.title", "\"Star Duel\""));
    EXPECT_TRUE(draft.isChanged());
    EXPECT_EQ(draft.getRemovedPlugins(), std::vector<std::string>{"aylo.Text"});
    EXPECT_EQ(read(), before);
    ASSERT_TRUE(draft.apply());
    EXPECT_FALSE(draft.isChanged());
    EXPECT_TRUE(draft.getRemovedPlugins().empty());
    EXPECT_EQ(read(), "engine.settings.plugins = { \"aylo.Mesh\" }\n\nengine.settings.window.title = \"Star Duel\"\n");
}

TEST_F(EditorProjectDraft, FollowsTheFileUntilSomethingChanges) {
    draft.follow(file);
    write("engine.settings.network.port = 1\n");
    draft.follow(file);
    EXPECT_EQ(draft.text().find("network.port").text, "1");
    ASSERT_TRUE(draft.text().set("network.port", "2"));
    write("engine.settings.network.port = 3\n");
    draft.follow(file);
    EXPECT_TRUE(draft.isStale());
    EXPECT_FALSE(draft.apply());
    EXPECT_EQ(read(), "engine.settings.network.port = 3\n");
    draft.revert();
    EXPECT_FALSE(draft.isStale());
    EXPECT_EQ(draft.text().find("network.port").text, "3");
}

TEST(EditorSettingsCatalog, GivesEachSettingADefaultOfItsKind) {
    std::set<std::string_view> paths;
    for (const project::SettingInfo& setting : project::getSettings()) {
        EXPECT_TRUE(paths.insert(setting.path).second) << setting.path;
        EXPECT_FALSE(setting.label.empty()) << setting.path;
        EXPECT_FALSE(setting.help.empty()) << setting.path;
        switch (setting.kind) {
            case project::SettingKind::kText:
            case project::SettingKind::kScene:
            case project::SettingKind::kTextEditor:
                EXPECT_TRUE(project::readString(setting.fallback)) << setting.path;
                break;
            case project::SettingKind::kSwitch:
                EXPECT_TRUE(setting.fallback == "true" || setting.fallback == "false") << setting.path;
                break;
            case project::SettingKind::kInteger:
            case project::SettingKind::kNumber:
                EXPECT_TRUE(project::readNumber(setting.fallback)) << setting.path;
                break;
            case project::SettingKind::kNumbers:
            case project::SettingKind::kColor:
                EXPECT_TRUE(project::readNumbers(setting.fallback)) << setting.path;
                break;
        }
    }
}

TEST(EditorSettingsCatalog, TellsWhatAPluginIsFor) {
    EXPECT_FALSE(project::describePlugin("aylo.Mesh").empty());
    EXPECT_TRUE(project::describePlugin("demo.Greeter").empty());
    EXPECT_TRUE(project::isImplicitPlugin("aylo.Editor"));
    EXPECT_FALSE(project::isImplicitPlugin("aylo.Mesh"));
}
