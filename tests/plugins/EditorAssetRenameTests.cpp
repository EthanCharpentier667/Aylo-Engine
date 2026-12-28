/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorAssetRenameTests
*/

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

#include "editor/refactor/AssetRename.hpp"

namespace refactor = aylo::editor::refactor;
using refactor::AssetRename;
using refactor::GameFile;
using refactor::GameFolder;

namespace {
/// @return @p text of the asset @p file after @p rename.
std::string inAsset(std::string_view text, const std::string& file, const AssetRename& rename) {
    return refactor::applyRename(text, GameFile{.before = file, .after = file}, rename).text;
}

/// @return @p text of the script @p file after @p rename.
std::string inScript(std::string_view text, const std::string& file, const AssetRename& rename) {
    return refactor::applyRename(text, GameFile{.where = GameFolder::kScripts, .before = file, .after = file}, rename)
        .text;
}

const AssetRename kMaterial{.from = "materials/red.material", .to = "materials/brick.material"};
const AssetRename kModule{.where = GameFolder::kScripts, .from = "shared/rules.luau", .to = "shared/laws.luau"};
}  // namespace

TEST(AssetRename, ChangesTheWholePathOnly) {
    EXPECT_EQ(inAsset(R"(material = "materials/red.material")", "scenes/main.scene", kMaterial),
              R"(material = "materials/brick.material")");
    // Another file, a longer name, a text that is not between quotes.
    for (const std::string_view other :
         {R"("materials/dark/red.material")", R"("my materials/red.material")", R"("materials/red.material2")",
          "materials/red.material", R"("materials/red.material)"}) {
        EXPECT_EQ(inAsset(other, "scenes/main.scene", kMaterial), other);
    }
}

TEST(AssetRename, CountsEachNameAndKeepsWhatFollowsTheHash) {
    const AssetRename model{.from = "models/car.glb", .to = "models/truck.glb"};
    const auto renamed = refactor::applyRename(R"(["models/car.glb#Wheel", 'models/car.glb'])", GameFile{}, model);
    EXPECT_EQ(renamed.text, R"(["models/truck.glb#Wheel", 'models/truck.glb'])");
    EXPECT_EQ(renamed.count, 2U);
}

TEST(AssetRename, FollowsAPathFromTheFolderOfItsFile) {
    const AssetRename include{.from = "shaders/noise.glsl", .to = "shaders/perlin.glsl"};
    EXPECT_EQ(inAsset(R"(#include "noise.glsl")", "shaders/water.glsl", include), R"(#include "perlin.glsl")");
    EXPECT_EQ(inAsset(R"(#include "../noise.glsl")", "shaders/sea/water.glsl", include),
              R"(#include "../perlin.glsl")");
    EXPECT_EQ(inAsset(R"(#include "noise.glsl")", "other/water.glsl", include), R"(#include "noise.glsl")");
}

TEST(AssetRename, AFolderTakesWhatItHoldsAlong) {
    const AssetRename folder{.from = "props", .to = "furniture", .folder = true};
    EXPECT_EQ(inAsset(R"("props/chair.glb" "props" "propsy/a.png")", "a.scene", folder),
              R"("furniture/chair.glb" "props" "propsy/a.png")");
    // What names its neighbour goes on naming it.
    EXPECT_EQ(refactor::applyRename(R"("chair.png")",
                                    GameFile{.before = "props/chair.gltf", .after = "furniture/chair.gltf"}, folder)
                  .count,
              0U);
}

TEST(AssetRename, ScriptsNameAssetsAndModules) {
    EXPECT_EQ(inScript("local m = 'materials/red.material' -- it's red", "client/main.luau", kMaterial),
              "local m = 'materials/brick.material' -- it's red");
    EXPECT_EQ(inScript(R"(require("@scripts/shared/rules"))", "server/main.luau", kModule),
              R"(require("@scripts/shared/laws"))");
    EXPECT_EQ(inScript(R"(require("../shared/rules") require("./rules"))", "server/main.luau", kModule),
              R"(require("../shared/laws") require("./rules"))");
    EXPECT_EQ(inScript(R"(require("./rules"))", "shared/init.luau", kModule), R"(require("./laws"))");
    EXPECT_EQ(inScript(R"(print("shared/rules"))", "server/main.luau", kModule), R"(print("shared/rules"))");
}

TEST(AssetRename, ProjectLuauNamesItsEntriesWithoutTheAlias) {
    const auto project = [](std::string_view text, const AssetRename& rename) {
        return refactor::applyRename(text, GameFile{.project = true}, rename).text;
    };
    EXPECT_EQ(project(R"(scripts.server = "shared/rules")", kModule), R"(scripts.server = "shared/laws")");
    EXPECT_EQ(project(R"(scene = "materials/red.material")", kMaterial), R"(scene = "materials/brick.material")");
}

TEST(AssetRename, WritesTheFilesOfTheGame) {
    const std::filesystem::path game = std::filesystem::temp_directory_path() / "aylo_rename_test";
    std::filesystem::remove_all(game);
    std::filesystem::create_directories(game / "assets" / "scenes");
    std::filesystem::create_directories(game / "scripts");
    const auto write = [&](const char* path, std::string_view text) {
        std::ofstream{game / path, std::ios::binary} << text;
    };
    const auto read = [&](const char* path) {
        std::ifstream in{game / path, std::ios::binary};
        return std::string{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    };
    write("assets/scenes/main.scene", "material = \"materials/red.material\"\r\n");
    write("assets/picture.png", std::string_view{"\0\"materials/red.material\"", 25});
    write("scripts/main.luau", "local path = folder .. \"red.material\"");
    write("project.luau", "engine.settings.x = \"materials/red.material\"");
    const refactor::RenameReport report = refactor::updateReferences(game, kMaterial);
    ASSERT_EQ(report.changed.size(), 2U);
    EXPECT_EQ(report.changed.front().path, "assets/scenes/main.scene");
    EXPECT_EQ(read("assets/scenes/main.scene"), "material = \"materials/brick.material\"\r\n");
    EXPECT_EQ(read("project.luau"), "engine.settings.x = \"materials/brick.material\"");
    EXPECT_EQ(read("assets/picture.png").size(), 25U);  // no text: left alone
    // A name built by a script cannot be followed: it is said.
    ASSERT_EQ(report.mentions.size(), 1U);
    EXPECT_EQ(report.mentions.front(), "scripts/main.luau");
    std::filesystem::remove_all(game);
}
