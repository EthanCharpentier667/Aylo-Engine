/*
** EPITECH PROJECT, 2026
** aylo
** File description:
** EditorPreviewTests
*/

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/geometric.hpp>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "FakeBackend.hpp"
#include "TestImages.hpp"
#include "TestModels.hpp"
#include "aylo/contract/platform/exceptions/PlatformExceptions.hpp"
#include "aylo/contract/renderer/drawing/Texture.hpp"
#include "aylo/contract/renderer/view/Picture.hpp"
#include "aylo/contract/renderer/view/View3D.hpp"
#include "aylo/ecs/app/App.hpp"
#include "aylo/ecs/schedule/RunMode.hpp"
#include "aylo/ecs/world/World.hpp"
#include "core/asset/AssetId.hpp"
#include "core/asset/exceptions/AssetExceptions.hpp"
#include "core/vfs/DirectorySource.hpp"
#include "editor/panels/AssetKind.hpp"
#include "editor/preview/AssetPreview.hpp"
#include "editor/preview/ModelFile.hpp"
#include "editor/preview/Subject.hpp"
#include "editor/preview/Thumbnails.hpp"
#include "plugins/AssetDirectory.hpp"
#include "plugins/animation/AnimationPlugin.hpp"
#include "plugins/capsule/Capsule.hpp"
#include "plugins/capsule/CapsulePlugin.hpp"
#include "plugins/capsule/Capsules.hpp"
#include "plugins/graphics/ImageDecoding.hpp"
#include "plugins/mesh/MeshAssets.hpp"
#include "plugins/mesh/MeshPlugin.hpp"
#include "plugins/mesh/MeshRenderer.hpp"
#include "plugins/shader/MaterialAssets.hpp"
#include "plugins/shape/ShapeRenderer.hpp"
#include "plugins/transform/Transform.hpp"

namespace {
namespace capsule = aylo::plugins::capsule;
namespace cr = aylo::contract::renderer;
namespace preview = aylo::editor::preview;
using aylo::core::asset::AssetId;
using aylo::editor::panels::AssetKind;
using aylo::plugins::graphics::DecodedImage;
using aylo::plugins::mesh::MeshRenderer;
using aylo::plugins::shape::ShapeRenderer;
using aylo::plugins::transform::Transform2D;
using aylo::plugins::transform::Transform3D;

constexpr std::string_view kMeshShader =
    "#pragma mesh\nuniform vec4 tint = vec4(1.0);\nvoid fragment() { COLOR *= tint; }\n";
constexpr std::string_view kSpriteShader = "#pragma sprite\nvoid fragment() {}\n";

/// @return An image of @p size with the colours @p pixels, 4 bytes each.
DecodedImage imageOf(glm::uvec2 size, const std::vector<std::uint8_t>& pixels) {
    DecodedImage image{.size = size, .pixels = {}, .hdr = false};
    std::ranges::transform(pixels, std::back_inserter(image.pixels),
                           [](std::uint8_t channel) { return std::byte{channel}; });
    return image;
}

/// @brief An App with every plugin a preview shows something of, on a folder of assets of its own, and a renderer that
/// records the pictures.
class EditorPreviewTest : public ::testing::Test {
  protected:
    void SetUp() override {
        state->drawsPictures = true;
        state->shaders = true;
        app.insertResource(aylo::plugins::AssetDirectory{.path = assets.root()});
        aylo::test::plugins::addDrawingPlugins(app, aylo::test::plugins::makeFakeRegistry(state),
                                               aylo::test::plugins::makeFakeSettings());
        app.addPlugin(capsule::CapsulePlugin{});
        app.addPlugin(aylo::plugins::animation::AnimationPlugin{});
        app.addPlugin(aylo::plugins::mesh::MeshPlugin{});
    }

    aylo::ecs::World& world() { return app.getWorld(); }
    capsule::Capsules& capsules() { return *world().getResources().getMut<capsule::Capsules>(); }

    /// @brief Runs frames of the game until @p isDone, a few seconds at most: files are read by another thread.
    template <typename Step, typename IsDone>
    void runUntil(Step step, IsDone isDone) {
        for (int frame = 0; frame < 2000 && !isDone(); ++frame) {
            step();
            app.runFrame();
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        EXPECT_TRUE(isDone());
    }

    /// @brief Asks for the thumbnail of @p path until it has a picture or an error. @return It.
    preview::Thumbnails::Thumbnail makeThumbnail(const std::string& path, AssetKind kind) {
        preview::Thumbnails::Thumbnail found;
        runUntil(
            [&] {
                static_cast<void>(thumbnails.find(path, kind, written));
                thumbnails.update(world(), assets.root(), renderer);
                found = thumbnails.find(path, kind, written);
            },
            [&] { return found.texture != cr::TextureId{} || !found.error.empty(); });
        return found;
    }

    /// @brief Shows @p path in the preview for one frame.
    void showAsset(const std::string& path, AssetKind kind) {
        shown.show(path, kind, written, {300, 200});
        shown.update(world(), assets.root(), renderer);
    }

    const aylo::test::plugins::AssetsFolder assets;
    const std::shared_ptr<aylo::test::plugins::FakeBackendState> state{
        std::make_shared<aylo::test::plugins::FakeBackendState>()};
    aylo::ecs::App app{aylo::ecs::RunMode::kStandalone};
    aylo::test::plugins::FakeRenderer renderer{state};
    preview::Thumbnails thumbnails;
    preview::AssetPreview shown;
    std::filesystem::file_time_type written;  ///< When the files say they were written.
};
}  // namespace

TEST(PictureContract, ARendererWithoutPicturesRefusesThem) {
    const auto state = std::make_shared<aylo::test::plugins::FakeBackendState>();
    aylo::test::plugins::FakeRenderer renderer{state};
    EXPECT_FALSE(renderer.supportsPictures());
    EXPECT_THROW(static_cast<void>(renderer.drawPicture({}, {})),
                 aylo::contract::platform::exceptions::UnsupportedFeatureException);
}

TEST(EditorPreviewShrink, KeepsTheProportionsAndAveragesThePixels) {
    // 4x2: a red half, then a blue one.
    std::vector<std::uint8_t> pixels;
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 4; ++x) {
            const bool isRed = x < 2;
            pixels.insert(pixels.end(), {static_cast<std::uint8_t>(isRed ? 255 : 0), 0,
                                         static_cast<std::uint8_t>(isRed ? 0 : 255), 255});
        }
    }
    const DecodedImage small = preview::shrink(imageOf({4, 2}, pixels), 2);
    EXPECT_EQ(small.size, glm::uvec2(2, 1));
    EXPECT_EQ(small.pixels, imageOf({2, 1}, {255, 0, 0, 255, 0, 0, 255, 255}).pixels);
}

TEST(EditorPreviewShrink, WhatIsTransparentGivesNoColour) {
    const DecodedImage small = preview::shrink(imageOf({2, 1}, {200, 100, 50, 255, 0, 255, 0, 0}), 1);
    EXPECT_EQ(small.pixels, imageOf({1, 1}, {200, 100, 50, 128}).pixels);
}

TEST(EditorPreviewShrink, LeavesASmallImageAloneAndNeverLosesASide) {
    const std::vector<std::uint8_t> pixels{1, 2, 3, 4, 5, 6, 7, 8};
    EXPECT_EQ(preview::shrink(imageOf({2, 1}, pixels), 2).pixels, imageOf({2, 1}, pixels).pixels);
    EXPECT_EQ(preview::shrink(imageOf({64, 1}, std::vector<std::uint8_t>(256, 9)), 4).size, glm::uvec2(4, 1));
}

TEST(EditorPreviewShrink, BringsAnHdrImageBackToColours) {
    const glm::vec4 light{8.0F, 0.0F, 0.5F, 1.0F};
    DecodedImage image{.size = {1, 1}, .pixels = std::vector<std::byte>(sizeof(light)), .hdr = true};
    std::memcpy(image.pixels.data(), &light, sizeof(light));
    const DecodedImage small = preview::shrink(image, 16);
    EXPECT_FALSE(small.hdr);
    ASSERT_EQ(small.pixels.size(), 4U);
    EXPECT_GT(std::to_integer<int>(small.pixels[0]), std::to_integer<int>(small.pixels[2]));
    EXPECT_EQ(std::to_integer<int>(small.pixels[1]), 0);
}

TEST_F(EditorPreviewTest, AModelIsReadWithItsImagesAndCreated) {
    assets.writePanel();
    const aylo::core::vfs::DirectorySource source{assets.root()};
    const preview::ModelFile file = preview::readModelFile("models/panel.gltf", source, 1);
    ASSERT_EQ(file.parts.size(), 2U);
    ASSERT_EQ(file.textures.size(), 2U);  // the same image, as colours and as data
    EXPECT_NE(file.textures[0].linear, file.textures[1].linear);
    EXPECT_EQ(file.textures[0].image.size, glm::uvec2(1, 1));  // shrunk

    const preview::GpuModel model = preview::createModel(file, renderer);
    ASSERT_EQ(state->createdStaticMeshes.size(), 1U);
    const cr::StaticMeshPart& panel = state->createdStaticMeshes[0].parts.at(0);
    EXPECT_EQ(panel.texture, panel.emissiveTexture);
    EXPECT_NE(panel.normalTexture, panel.texture);
    EXPECT_EQ(state->createdStaticMeshes[0].parts.at(1).texture, cr::TextureId{});
    EXPECT_EQ(model.bounds.max, glm::vec3(1.0F, 1.0F, 0.0F));

    preview::destroyModel(model, renderer);
    EXPECT_EQ(state->destroyedStaticMeshes, (std::vector{model.mesh}));
    EXPECT_EQ(state->destroyedTextures, model.textures);
}

TEST_F(EditorPreviewTest, AModelTheRendererRefusesLeavesNothingInIt) {
    assets.writeTriangle();
    const preview::ModelFile file =
        preview::readModelFile("models/tri.gltf", aylo::core::vfs::DirectorySource{assets.root()}, 64);
    state->draws3D = false;
    EXPECT_THROW(static_cast<void>(preview::createModel(file, renderer)),
                 aylo::contract::platform::exceptions::UnsupportedFeatureException);
    EXPECT_EQ(state->destroyedTextures.size(), state->createdTextures.size());
}

TEST_F(EditorPreviewTest, AModelMissesAnImageButNotItsFile) {
    assets.write("models/tri.gltf", aylo::test::plugins::kTriangle);
    assets.write("models/tri.bin", aylo::test::plugins::triangleBuffer());  // no tex.png
    const aylo::core::vfs::DirectorySource source{assets.root()};
    const preview::ModelFile file = preview::readModelFile("models/tri.gltf", source, 64);
    EXPECT_TRUE(file.textures.empty());
    EXPECT_EQ(file.mesh.indices.size(), 3U);
    EXPECT_THROW(static_cast<void>(preview::readModelFile("models/none.glb", source, 64)),
                 aylo::core::asset::exceptions::AssetLoadException);
}

TEST_F(EditorPreviewTest, ACapsuleShowsItsModelsWhereTheyAreAndThoseItNests) {
    aylo::ecs::Components& components = world().getComponents();
    const AssetId cube = AssetId::fromPath("@aylo/cube.mesh");
    capsule::Capsule lamp{"lamp.actor"};
    lamp.editNode(0).values.set(components, Transform3D{});
    const std::uint32_t bulb = lamp.addNode("Bulb", 0);
    lamp.editNode(bulb).values.set(components, Transform3D{.position = {0.0F, 2.0F, 0.0F}});
    lamp.editNode(bulb).values.set(components, MeshRenderer{.mesh = cube});
    const capsule::CapsuleId id = capsules().define(std::move(lamp)).getId();
    capsule::Capsule room{"room.scene"};
    room.editNode(0).values.set(components, Transform3D{.position = {10.0F, 0.0F, 0.0F}});
    const std::uint32_t nested = room.addNode("Lamp", 0);
    room.editNode(nested).instance = capsule::CapsuleRef{.id = id, .path = "lamp.actor"};
    room.editNode(nested).values.set(components, Transform3D{.position = {0.0F, 0.0F, 5.0F}});
    capsules().define(std::move(room));

    // The capsule file has its model loaded when it is read; one made in code asks for it.
    static_cast<void>(world().getResources().getMut<aylo::plugins::mesh::MeshAssets>()->load("@aylo/cube.mesh"));
    EXPECT_EQ(preview::capsuleSubject(world(), "room.scene").state, preview::SubjectState::kLoading);
    app.runFrame();
    app.runFrame();
    const preview::Subject subject = preview::capsuleSubject(world(), "room.scene");
    EXPECT_EQ(subject.state, preview::SubjectState::kReady);
    ASSERT_EQ(subject.models.size(), 1U);
    EXPECT_EQ(glm::vec3{subject.models[0].draw.world[3]}, glm::vec3(10.0F, 2.0F, 5.0F));
    EXPECT_LT(glm::distance(subject.min, glm::vec3(9.5F, 1.5F, 4.5F)), 1e-3F);
    EXPECT_LT(glm::distance(subject.max, glm::vec3(10.5F, 2.5F, 5.5F)), 1e-3F);

    EXPECT_EQ(preview::capsuleVersions(world(), "room.scene").size(), 2U);
    const std::vector<std::uint32_t> before = preview::capsuleVersions(world(), "room.scene");
    capsules().define(capsule::Capsule{"lamp.actor"});
    EXPECT_NE(preview::capsuleVersions(world(), "room.scene"), before);  // a nested one changed
}

TEST_F(EditorPreviewTest, ACapsuleWithoutAModelShowsItsShapesTheLowestLayerFirst) {
    aylo::ecs::Components& components = world().getComponents();
    capsule::Capsule face{"face.actor"};
    face.editNode(0).values.set(components, Transform2D{.position = {100.0F, 50.0F}});
    const std::uint32_t front = face.addNode("Front", 0);
    face.editNode(front).values.set(components, Transform2D{});
    face.editNode(front).values.set(components,
                                    ShapeRenderer{.kind = cr::ShapeKind::kCircle, .radius = 5.0F, .layer = 2});
    const std::uint32_t back = face.addNode("Back", 0);
    face.editNode(back).values.set(components, Transform2D{});
    face.editNode(back).values.set(components,
                                   ShapeRenderer{.kind = cr::ShapeKind::kCircle, .radius = 20.0F, .layer = 1});
    capsules().define(std::move(face));

    const preview::Subject subject = preview::capsuleSubject(world(), "face.actor");
    EXPECT_EQ(subject.state, preview::SubjectState::kReady);
    ASSERT_EQ(subject.shapes.size(), 2U);
    EXPECT_FLOAT_EQ(subject.shapes[0].radius, 20.0F);
    EXPECT_EQ(subject.areaMin, glm::vec2(80.0F, 30.0F));
    EXPECT_EQ(subject.areaMax, glm::vec2(120.0F, 70.0F));

    // All of it in the picture, whatever its proportions.
    const cr::Picture picture = preview::makePicture(subject, {}, {400, 100});
    EXPECT_EQ(picture.view.position, glm::vec2(100.0F, 50.0F));
    const float zoom = std::get<cr::Orthographic>(picture.view.projection).zoom;
    EXPECT_LE(40.0F * zoom, 100.0F);
    EXPECT_GT(40.0F * zoom, 80.0F);
}

TEST_F(EditorPreviewTest, AnEmptyOrUnknownCapsuleShowsNothing) {
    capsules().define(capsule::Capsule{"empty.scene"});
    EXPECT_EQ(preview::capsuleSubject(world(), "empty.scene").state, preview::SubjectState::kEmpty);
    EXPECT_EQ(preview::capsuleSubject(world(), "none.scene").state, preview::SubjectState::kEmpty);
    EXPECT_TRUE(preview::capsuleVersions(world(), "none.scene").empty());
}

TEST(EditorPreviewPicture, FramesAModelOfAnySize) {
    for (const float size : {0.01F, 1.0F, 500.0F}) {
        SCOPED_TRACE(size);
        const preview::GpuModel model{.mesh = {.index = 1, .generation = 1},
                                      .textures = {},
                                      .bounds = {.min = glm::vec3{0.0F}, .max = glm::vec3{size}}};
        const cr::Picture picture = preview::makePicture(preview::modelSubject(model), {}, {200, 100});
        EXPECT_EQ(picture.models.size(), 1U);
        EXPECT_FALSE(picture.lights.empty());
        const auto& seen = std::get<cr::Perspective>(picture.view3D.projection);
        const float distance = glm::distance(picture.view3D.position, glm::vec3{size * 0.5F});
        const float radius = glm::length(glm::vec3{size}) * 0.5F;
        EXPECT_GT(distance * std::sin(seen.fieldOfView * 0.5F), radius);  // the sphere around it fits
        EXPECT_LT(seen.nearPlane, distance - radius);
        EXPECT_GT(seen.farPlane, distance + radius);
        const cr::Picture closer = preview::makePicture(preview::modelSubject(model), {.zoom = 2.0F}, {200, 100});
        EXPECT_NEAR(glm::distance(closer.view3D.position, glm::vec3{size * 0.5F}), distance / 2.0F, distance * 1e-3F);
    }
}

TEST_F(EditorPreviewTest, AMaterialIsShownOnAModelOrASquareAsItsShaderDraws) {
    assets.write("solid.glsl", kMeshShader);
    assets.write("flat.glsl", kSpriteShader);
    assets.write("solid.material", R"({"shader": "solid.glsl"})");
    assets.write("flat.material", R"({"shader": "flat.glsl"})");
    for (const std::string path : {"solid.material", "flat.material"}) {
        EXPECT_EQ(preview::ensureMaterial(world(), path), "");
    }
    const cr::TextureId square{.index = 7, .generation = 1};
    const auto subjectOf = [&](const std::string& path, preview::MaterialShape shape) {
        return preview::materialSubject(world(), path, shape, square);
    };
    preview::Subject solid;
    runUntil([&] { solid = subjectOf("solid.material", preview::MaterialShape::kCube); },
             [&] { return solid.state == preview::SubjectState::kReady; });
    ASSERT_EQ(solid.models.size(), 1U);
    EXPECT_NE(solid.models[0].draw.material, cr::MaterialId{});
    EXPECT_EQ(solid.max, glm::vec3(0.5F));
    const preview::Subject flat = subjectOf("flat.material", preview::MaterialShape::kCube);
    EXPECT_TRUE(flat.models.empty());
    ASSERT_EQ(flat.sprites.size(), 1U);
    EXPECT_EQ(flat.sprites[0].texture, square);
    EXPECT_NE(flat.sprites[0].material, cr::MaterialId{});
}

TEST_F(EditorPreviewTest, AMaterialOrAShaderThatCannotBeReadSaysWhy) {
    assets.write("broken.material", "{ not json");
    assets.write("broken.glsl", "#pragma mesh\nvoid fragment() { COLOR = nope; }\n");
    EXPECT_NE(preview::ensureMaterial(world(), "broken.material").find("broken.material"), std::string::npos);
    EXPECT_NE(preview::ensureShader(world(), "broken.glsl").find("nope"), std::string::npos);
    const preview::Thumbnails::Thumbnail thumbnail = makeThumbnail("broken.glsl", AssetKind::kShader);
    EXPECT_EQ(thumbnail.texture, cr::TextureId{});
    EXPECT_NE(thumbnail.error.find("nope"), std::string::npos);
    showAsset("broken.glsl", AssetKind::kShader);
    EXPECT_EQ(shown.getTexture(), cr::TextureId{});
    EXPECT_NE(shown.getError().find("nope"), std::string::npos);
}

TEST_F(EditorPreviewTest, OnlyWhatCanBeSeenHasAThumbnail) {
    for (const AssetKind kind : {AssetKind::kImage, AssetKind::kModel, AssetKind::kMaterial, AssetKind::kShader,
                                 AssetKind::kScene, AssetKind::kActor, AssetKind::kCapsule}) {
        EXPECT_TRUE(preview::Thumbnails::hasPicture(kind));
    }
    EXPECT_FALSE(preview::Thumbnails::hasPicture(AssetKind::kScript));
    EXPECT_FALSE(preview::Thumbnails::hasPicture(AssetKind::kOther));
}

TEST_F(EditorPreviewTest, AnImageIsItsOwnThumbnailMadeAgainWhenItIsWritten) {
    assets.write("hero.png", aylo::test::plugins::twoPixelPng());
    const preview::Thumbnails::Thumbnail first = makeThumbnail("hero.png", AssetKind::kImage);
    EXPECT_EQ(first.size, glm::uvec2(2, 1));
    EXPECT_TRUE(state->pictures.empty());
    const std::size_t made = state->createdTextures.size();
    for (int update = 0; update < 5; ++update) {
        static_cast<void>(thumbnails.find("hero.png", AssetKind::kImage, written));
        thumbnails.update(world(), assets.root(), renderer);
    }
    EXPECT_EQ(state->createdTextures.size(), made);  // nothing changed: not made again

    written += std::chrono::seconds{1};
    preview::Thumbnails::Thumbnail again = first;
    runUntil(
        [&] {
            again = thumbnails.find("hero.png", AssetKind::kImage, written);
            EXPECT_NE(again.texture, cr::TextureId{});  // the old one meanwhile
            thumbnails.update(world(), assets.root(), renderer);
        },
        [&] { return again.texture != first.texture; });
    EXPECT_EQ(state->destroyedTextures, (std::vector{first.texture}));
}

TEST_F(EditorPreviewTest, AModelHasAPictureAndIsNotKeptNorLoadedByTheGame) {
    assets.writeTriangle();
    const preview::Thumbnails::Thumbnail thumbnail = makeThumbnail("models/tri.gltf", AssetKind::kModel);
    EXPECT_EQ(thumbnail.size, glm::uvec2(preview::Thumbnails::kSide));
    ASSERT_EQ(state->pictures.size(), 1U);
    EXPECT_EQ(state->pictures[0].models.size(), 1U);
    EXPECT_TRUE(state->destroyedStaticMeshes.empty());  // the frame that draws it is not over
    for (int update = 0; update < 10; ++update) {
        static_cast<void>(thumbnails.find("models/tri.gltf", AssetKind::kModel, written));
        thumbnails.update(world(), assets.root(), renderer);
    }
    EXPECT_EQ(state->destroyedStaticMeshes.size(), 1U);
    EXPECT_EQ(thumbnails.getCount(), 1U);
    const auto* meshes = world().getResources().get<aylo::plugins::mesh::MeshAssets>();
    EXPECT_EQ(meshes->get(AssetId::fromPath("models/tri.gltf")), nullptr);
}

TEST_F(EditorPreviewTest, AFileThatCannotBeReadHasAnErrorAndIsNotTriedAgain) {
    assets.write("models/broken.glb", std::string_view{"nothing"});
    const preview::Thumbnails::Thumbnail thumbnail = makeThumbnail("models/broken.glb", AssetKind::kModel);
    EXPECT_EQ(thumbnail.texture, cr::TextureId{});
    EXPECT_NE(thumbnail.error.find("broken.glb"), std::string::npos);
    assets.writeTriangle();
    // The next one on screen gets its turn.
    preview::Thumbnails::Thumbnail other;
    runUntil(
        [&] {
            static_cast<void>(thumbnails.find("models/broken.glb", AssetKind::kModel, written));
            other = thumbnails.find("models/tri.gltf", AssetKind::kModel, written);
            thumbnails.update(world(), assets.root(), renderer);
        },
        [&] { return other.texture != cr::TextureId{}; });
}

TEST_F(EditorPreviewTest, AThumbnailFollowsItsMaterialAndItsCapsule) {
    assets.write("solid.glsl", kMeshShader);
    assets.write("solid.material", R"({"shader": "solid.glsl"})");
    static_cast<void>(makeThumbnail("solid.material", AssetKind::kMaterial));
    const auto keepOn = [&](const std::string& path, AssetKind kind) {
        for (int update = 0; update < 5; ++update) {
            static_cast<void>(thumbnails.find(path, kind, written));
            thumbnails.update(world(), assets.root(), renderer);
            app.runFrame();
        }
    };
    keepOn("solid.material", AssetKind::kMaterial);
    std::size_t made = state->pictures.size();
    keepOn("solid.material", AssetKind::kMaterial);
    EXPECT_EQ(state->pictures.size(), made);
    const AssetId material = AssetId::fromPath("solid.material");
    world().getResources().getMut<aylo::plugins::shader::MaterialAssets>()->setValue(material, "tint", glm::vec4{0.5F});
    keepOn("solid.material", AssetKind::kMaterial);
    EXPECT_GT(state->pictures.size(), made);

    const auto define = [&](float radius) {
        capsule::Capsule dot{"dot.actor"};
        dot.editNode(0).values.set(world().getComponents(), Transform2D{});
        dot.editNode(0).values.set(world().getComponents(),
                                   ShapeRenderer{.kind = cr::ShapeKind::kCircle, .radius = radius});
        capsules().define(std::move(dot));
    };
    define(5.0F);
    static_cast<void>(makeThumbnail("dot.actor", AssetKind::kActor));
    made = state->pictures.size();
    keepOn("dot.actor", AssetKind::kActor);
    EXPECT_EQ(state->pictures.size(), made);
    define(9.0F);
    keepOn("dot.actor", AssetKind::kActor);
    ASSERT_EQ(state->pictures.size(), made + 1);
    EXPECT_FLOAT_EQ(state->pictures.back().shapes.at(0).radius, 9.0F);
}

TEST_F(EditorPreviewTest, ForgetsTheOldestThumbnailsPastTheMostKept) {
    const auto define = [&](const std::string& path) {
        capsule::Capsule dot{path};
        dot.editNode(0).values.set(world().getComponents(), Transform2D{});
        dot.editNode(0).values.set(world().getComponents(), ShapeRenderer{});
        capsules().define(std::move(dot));
    };
    constexpr std::size_t kFiles = preview::Thumbnails::kMostKept + 10;
    for (std::size_t file = 0; file < kFiles; ++file) {
        const std::string path = std::format("dot{}.actor", file);
        define(path);
        static_cast<void>(thumbnails.find(path, AssetKind::kActor, written));
        thumbnails.update(world(), assets.root(), renderer);
    }
    EXPECT_EQ(state->pictures.size(), kFiles);
    EXPECT_LE(thumbnails.getCount(), preview::Thumbnails::kMostKept + 1);
    EXPECT_GE(state->destroyedTextures.size(), 9U);
    EXPECT_NE(thumbnails.find(std::format("dot{}.actor", kFiles - 1), AssetKind::kActor, written).texture,
              cr::TextureId{});
    EXPECT_EQ(thumbnails.find("dot0.actor", AssetKind::kActor, written).texture, cr::TextureId{});
}

TEST_F(EditorPreviewTest, WithoutPicturesOnlyTheImagesHaveOne) {
    state->drawsPictures = false;
    assets.writeTriangle();
    preview::Thumbnails::Thumbnail image;
    runUntil(
        [&] {
            EXPECT_EQ(thumbnails.find("models/tri.gltf", AssetKind::kModel, written).texture, cr::TextureId{});
            image = thumbnails.find("models/tex.png", AssetKind::kImage, written);
            thumbnails.update(world(), assets.root(), renderer);
        },
        [&] { return image.texture != cr::TextureId{}; });
    showAsset("models/tri.gltf", AssetKind::kModel);
    EXPECT_EQ(shown.getTexture(), cr::TextureId{});
}

TEST_F(EditorPreviewTest, TheInspectorTurnsAModelAndSaysWhatItIs) {
    assets.writeTriangle();
    runUntil([&] { showAsset("models/tri.gltf", AssetKind::kModel); },
             [&] { return shown.getTexture() != cr::TextureId{}; });
    EXPECT_TRUE(shown.isIn3D());
    EXPECT_FALSE(shown.isLoading());
    EXPECT_EQ(shown.getSize(), glm::uvec2(300, 200));
    ASSERT_TRUE(shown.getFacts());
    EXPECT_EQ(shown.getFacts()->triangles, 1U);
    EXPECT_EQ(shown.getFacts()->vertices, 3U);

    const glm::vec3 before = state->pictures.back().view3D.position;
    const cr::TextureId texture = shown.getTexture();
    shown.turn({100.0F, 0.0F});
    showAsset("models/tri.gltf", AssetKind::kModel);
    EXPECT_NE(state->pictures.back().view3D.position, before);
    EXPECT_EQ(shown.getTexture(), texture);  // drawn over
    shown.turn({0.0F, 100000.0F});
    EXPECT_GT(shown.getOrbit().pitch, -1.58F);  // never over the top
    shown.zoom(1000.0F);
    EXPECT_LT(shown.getOrbit().zoom, 100.0F);

    // Another file is seen from the front again; none, and everything is freed.
    shown.show("models/tex.png", AssetKind::kImage, written, {300, 200});
    EXPECT_FLOAT_EQ(shown.getOrbit().zoom, 1.0F);
    shown.update(world(), assets.root(), renderer);
    EXPECT_EQ(state->destroyedStaticMeshes.size(), 1U);
    runUntil([&] { showAsset("models/tex.png", AssetKind::kImage); },
             [&] { return shown.getTexture() != cr::TextureId{}; });
    EXPECT_FALSE(shown.isIn3D());
    EXPECT_EQ(shown.getFacts()->imageSize, glm::uvec2(2, 1));
    const cr::TextureId image = shown.getTexture();
    shown.update(world(), assets.root(), renderer);
    EXPECT_EQ(shown.getTexture(), cr::TextureId{});
    EXPECT_EQ(state->destroyedTextures.back(), image);
}

TEST_F(EditorPreviewTest, TheInspectorShowsAMaterialOnTheShapeChosen) {
    assets.write("solid.glsl", kMeshShader);
    assets.write("solid.material", R"({"shader": "solid.glsl"})");
    runUntil([&] { showAsset("solid.material", AssetKind::kMaterial); },
             [&] { return shown.getTexture() != cr::TextureId{}; });
    const cr::StaticMeshId sphere = state->pictures.back().models.at(0).draw.mesh;
    shown.setShape(preview::MaterialShape::kPlane);
    const auto isOther = [&] { return state->pictures.back().models.at(0).draw.mesh != sphere; };
    runUntil([&] { showAsset("solid.material", AssetKind::kMaterial); }, isOther);
    // Drawn every frame: an edited value is seen at once.
    const std::size_t drawn = state->pictures.size();
    showAsset("solid.material", AssetKind::kMaterial);
    EXPECT_EQ(state->pictures.size(), drawn + 1);
}
