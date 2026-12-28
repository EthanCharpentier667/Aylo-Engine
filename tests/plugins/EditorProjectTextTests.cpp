/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorProjectTextTests
*/

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <vector>

#include "editor/project/ProjectText.hpp"

namespace {
namespace project = aylo::editor::project;
using project::PluginListed;
using project::ProjectText;
using project::ValueSource;

/// @return @p text once @p setting is @p literal in it.
std::string withSetting(const std::string& text, std::string_view setting, std::string_view literal) {
    ProjectText file{text};
    EXPECT_TRUE(file.set(setting, literal));
    return file.getText();
}

/// @return @p text once @p plugin is in its lists.
std::string withPlugin(const std::string& text, std::string_view plugin = "aylo.Mesh") {
    ProjectText file{text};
    EXPECT_TRUE(file.addPlugin(plugin));
    EXPECT_EQ(file.isListed(plugin), PluginListed::kAll);
    return file.getText();
}

/// @return @p text once @p plugin is off its lists.
std::string withoutPlugin(const std::string& text, std::string_view plugin) {
    ProjectText file{text};
    file.removePlugin(plugin);
    EXPECT_EQ(file.isListed(plugin), PluginListed::kNo);
    return file.getText();
}

/// The template of the engine 0.2.1: a list per branch.
constexpr const char* kTwoLists = R"(engine.settings.network.port = engine.args.port or 4242

if engine.isClient then
	engine.settings.network.host = engine.args.host or "127.0.0.1"

	if engine.args.headless then
		-- The client sends its inputs to the server, so it needs the input plugin even with no window.
		engine.settings.plugins = { "aylo.Input" }
	else
		engine.settings.plugins = { "aylo.graphics" }
		engine.settings.platform = "glfw"
		engine.settings.window.title = "My game"
	end
end
)";
}  // namespace

TEST(EditorProjectText, FindsAValueAndHowItIsGiven) {
    const ProjectText file{R"(-- engine.settings.window.title = "in a comment"
local WIDTH = 800
engine.settings.window.title = "Star Duel" -- the title
engine.settings.window.size = { WIDTH, 600 }
engine.settings.network.port = engine.args.port or 4242
engine.settings.physics = { gravity = { 0, -9.81 }, maxBodies = 1_000 }
engine.settings.name = if engine.isDebug then "a" else "b"
engine.settings.window.resizable = engine.isDebug and true or false
print(engine.settings.window.fullscreen)
)"};
    EXPECT_EQ(file.find("window.title").source, ValueSource::kWritten);
    EXPECT_EQ(file.find("window.title").text, R"("Star Duel")");
    EXPECT_EQ(file.find("window.size").source, ValueSource::kComputed);
    EXPECT_EQ(file.find("window.size").text, "{ WIDTH, 600 }");
    EXPECT_EQ(file.find("network.port").source, ValueSource::kFallback);
    EXPECT_EQ(file.find("network.port").text, "4242");
    EXPECT_EQ(file.find("physics.gravity").text, "{ 0, -9.81 }");
    EXPECT_EQ(file.find("physics.maxBodies").text, "1_000");
    EXPECT_EQ(file.find("name").source, ValueSource::kComputed);
    EXPECT_EQ(file.find("window.resizable").source, ValueSource::kComputed);
    EXPECT_EQ(file.find("window.fullscreen").source, ValueSource::kAbsent);
}

TEST(EditorProjectText, ChangesAValueWhereItIsWritten) {
    EXPECT_EQ(withSetting("engine.settings.window.title = 'a' -- mine\n", "window.title", R"("b")"),
              "engine.settings.window.title = \"b\" -- mine\n");
    EXPECT_EQ(withSetting("engine.settings.network.port = engine.args.port or 4242\n", "network.port", "5000"),
              "engine.settings.network.port = engine.args.port or 5000\n");
    EXPECT_EQ(
        withSetting("engine.settings.physics = {\n\tgravity = { 0, 9 }, -- down\n}\n", "physics.gravity", "{ 0, 0 }"),
        "engine.settings.physics = {\n\tgravity = { 0, 0 }, -- down\n}\n");
}

TEST(EditorProjectText, LeavesWhatItCannotChange) {
    ProjectText file{
        "engine.settings.window.size = { W, H }\nif a then\n\tengine.settings.name = \"a\"\nelse\n\t"
        "engine.settings.name = \"b\"\nend\n"};
    const std::string before = file.getText();
    EXPECT_FALSE(file.set("window.size", "{ 1, 2 }"));
    EXPECT_EQ(file.find("name").source, ValueSource::kSeveral);
    EXPECT_FALSE(file.set("name", R"("c")"));
    EXPECT_EQ(file.getText(), before);
}

TEST(EditorProjectText, AddsAMissingValueNextToItsSection) {
    EXPECT_EQ(withSetting("if engine.isClient then\n\tengine.settings.window.title = \"a\" -- mine\nend\n",
                          "window.resizable", "false"),
              "if engine.isClient then\n\tengine.settings.window.title = \"a\" -- mine\n\tengine.settings.window."
              "resizable = false\nend\n");
    // With no window yet: with the platform, in the same branch.
    EXPECT_EQ(
        withSetting("if engine.isClient then\n\tengine.settings.platform = \"glfw\"\nend\n", "window.title", R"("a")"),
        "if engine.isClient then\n\tengine.settings.platform = \"glfw\"\n\tengine.settings.window.title = "
        "\"a\"\nend\n");
    EXPECT_EQ(withSetting("local a = 1", "editor.scene", R"("a.scene")"),
              "local a = 1\n\nengine.settings.editor.scene = \"a.scene\"\n");
    EXPECT_EQ(withSetting("", "name", R"("a")"), "engine.settings.name = \"a\"\n");
    // After the whole table, not inside it.
    EXPECT_EQ(withSetting("engine.settings.window = {\r\n\ttitle = \"a\",\r\n}\r\n", "window.resizable", "true"),
              "engine.settings.window = {\r\n\ttitle = \"a\",\r\n}\r\nengine.settings.window.resizable = true\r\n");
}

TEST(EditorProjectText, AddsAPluginInTheStyleOfTheList) {
    EXPECT_EQ(withPlugin("engine.settings.plugins = {}\n"), "engine.settings.plugins = { \"aylo.Mesh\" }\n");
    EXPECT_EQ(withPlugin("engine.settings.plugins = { \"a\" }\n"),
              "engine.settings.plugins = { \"a\", \"aylo.Mesh\" }\n");
    EXPECT_EQ(withPlugin("engine.settings.plugins = {\n\t\"a\", -- first\n\t\"b\" -- last\n}\n"),
              "engine.settings.plugins = {\n\t\"a\", -- first\n\t\"b\", -- last\n\t\"aylo.Mesh\",\n}\n");
    EXPECT_EQ(withPlugin("engine.settings.plugins = {\n\t\"a\", \"b\",\n\t\"c\", \"d\",\n}\n"),
              "engine.settings.plugins = {\n\t\"a\", \"b\",\n\t\"c\", \"d\", \"aylo.Mesh\",\n}\n");
    EXPECT_EQ(withPlugin("engine.settings.network.port = 1\n"),
              "engine.settings.network.port = 1\n\nengine.settings.plugins = { \"aylo.Mesh\" }\n");
}

TEST(EditorProjectText, AddsAPluginToEachList) {
    ProjectText file{kTwoLists};
    EXPECT_EQ(file.getPluginListCount(), 2U);
    EXPECT_EQ(file.isListed("aylo.Input"), PluginListed::kSome);
    ASSERT_TRUE(file.addPlugin("aylo.Input"));
    ASSERT_TRUE(file.addPlugin("aylo.Mesh"));
    EXPECT_EQ(file.isListed("aylo.Input"), PluginListed::kAll);
    EXPECT_NE(file.getText().find("{ \"aylo.Input\", \"aylo.Mesh\" }"), std::string::npos);
    EXPECT_NE(file.getText().find("{ \"aylo.graphics\", \"aylo.Input\", \"aylo.Mesh\" }"), std::string::npos);
    EXPECT_EQ(file.getPlugins(), (std::vector<std::string>{"aylo.Input", "aylo.Mesh", "aylo.graphics"}));
    file.removePlugin("aylo.Mesh");
    file.removePlugin("aylo.Input");
    EXPECT_NE(file.getText().find("plugins = {}"), std::string::npos);
}

TEST(EditorProjectText, SaysWhenTheListIsNotInTheFile) {
    ProjectText file{"local plugins = { \"a\" }\nengine.settings.plugins = plugins\n"};
    const std::string before = file.getText();
    EXPECT_FALSE(file.addPlugin("aylo.Mesh"));
    EXPECT_EQ(file.getText(), before);
}

TEST(EditorProjectText, RemovesAPluginAndItsLine) {
    const std::string lines = "engine.settings.plugins = {\n\t\"a\",\n\t\"b\", -- why\n\t\"c\",\n}\n";
    EXPECT_EQ(withoutPlugin(lines, "b"), "engine.settings.plugins = {\n\t\"a\",\n\t\"c\",\n}\n");
    EXPECT_EQ(withoutPlugin(lines, "c"), "engine.settings.plugins = {\n\t\"a\",\n\t\"b\", -- why\n}\n");
    const std::string row = "engine.settings.plugins = { \"a\", \"b\", \"c\" }\n";
    EXPECT_EQ(withoutPlugin(row, "a"), "engine.settings.plugins = { \"b\", \"c\" }\n");
    EXPECT_EQ(withoutPlugin(row, "c"), "engine.settings.plugins = { \"a\", \"b\" }\n");
    EXPECT_EQ(withoutPlugin("engine.settings.plugins = { \"a\" }\n", "a"), "engine.settings.plugins = {}\n");
}

TEST(EditorProjectText, ReadsAndWritesLiterals) {
    EXPECT_EQ(project::readString(project::toLiteral("a \"b\" \\ \n é")), "a \"b\" \\ \n é");
    EXPECT_EQ(project::readString("'it\\'s'"), "it's");
    EXPECT_EQ(project::readString("4242"), std::nullopt);
    EXPECT_EQ(project::readNumber("-9.81"), -9.81);
    EXPECT_EQ(project::readNumber("1_000"), 1000.0);
    EXPECT_EQ(project::readNumber("abc"), std::nullopt);
    EXPECT_EQ(project::readNumbers("{ 1280, 720 }"), (std::vector<double>{1280.0, 720.0}));
    EXPECT_EQ(project::readNumbers("{ W, 720 }"), std::nullopt);
    EXPECT_EQ(project::toLiteral(4242.0), "4242");
    EXPECT_EQ(project::toLiteral(-9.81), "-9.81");
}
